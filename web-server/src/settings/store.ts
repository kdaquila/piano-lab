// The settings layer's one object: the settings piano-lab runs with. It reads settings.toml at
// startup, checks every change against the schema before the part that owns it applies it, and
// saves the file a second after the last change (and on stop). The parts that use the settings
// (the audio service; from 0.9 the web server too) get their values from here, and never touch
// the file.

import type { SettingInfo, SettingValue, SettingValues } from '@piano-lab/web-api';
import { withChanges } from './changes.ts';
import { displayPath, loadSettings, saveSettings, writeAtomically } from './files.ts';
import { sameValue } from './format.ts';
import { builtInValues, splitName, type SettingsSchema } from './schema.ts';
import { starterSettings } from './writing.ts';

/** Where the store logs: the web server's log. */
export interface SettingsLog {
    info(message: string): void;
    warn(message: string): void;
    error(message: string): void;
}

/** How long after the last change the file is saved, so a slider drag is one write. */
export const saveDelayMs = 1000;

/** A change refused by the schema: an unknown setting, or a value of the wrong kind or out of range. */
export class SettingsRefused extends Error {
    constructor(message: string) {
        super(message);
        this.name = 'SettingsRefused';
    }
}

/** What `SettingsStore` needs. */
export interface SettingsStoreOptions {
    /** The settings file, `settings.toml`. */
    file: string;
    /** Every part's settings, as one schema; nothing when the audio service's couldn't be read. */
    schema: SettingsSchema | undefined;
    log: SettingsLog;
    /**
     * Applies valid changes live (the audio service's `settings.set`), resolving with every one
     * of its settings after them, or rejecting with why not.
     */
    apply: (changes: SettingValues) => Promise<SettingValues>;
    /** A shorter `saveDelayMs`, for tests. */
    saveDelayMs?: number;
}

/** The settings piano-lab runs with. Create one with `SettingsStore.open`. */
export class SettingsStore {
    readonly #options: SettingsStoreOptions;
    readonly #schema: SettingsSchema;
    #values: Map<string, SettingValue>;
    /** The file's text as last read or written, so a save can tell if it was edited since. */
    #lastKnown: string | undefined;
    #saveTimer: NodeJS.Timeout | undefined;
    #saving: Promise<void> = Promise.resolve();

    private constructor(
        options: SettingsStoreOptions,
        values: Map<string, SettingValue>,
        lastKnown: string | undefined,
    ) {
        this.#options = options;
        this.#schema = options.schema ?? { sections: [], settings: [] };
        this.#values = values;
        this.#lastKnown = lastKnown;
    }

    /**
     * Reads the settings file, logging what it uses and every problem with it: a value that can't
     * be used keeps its built-in value, and a file that can't be read at all leaves the built-in
     * settings (and is kept as `.bak` by the first save). With no file yet, writes the starter
     * file, which lists every setting. Without a schema there's nothing to read the file with: it
     * isn't touched, and the built-in settings are used.
     */
    static async open(options: SettingsStoreOptions): Promise<SettingsStore> {
        const { file, schema, log } = options;
        if (schema === undefined) {
            return new SettingsStore(options, new Map(), undefined);
        }
        const loaded = await loadSettings(file, schema);
        if ('error' in loaded) {
            if (!loaded.missing) {
                log.error(`${loaded.error}; using the built-in settings`);
                return new SettingsStore(options, builtInValues(schema), undefined);
            }
            const starter = starterSettings(schema);
            const written = await writeAtomically(file, starter);
            if (written) {
                log.warn(`${written.error}; using the built-in settings`);
                return new SettingsStore(options, builtInValues(schema), undefined);
            }
            log.info(`wrote a settings file listing every setting: ${displayPath(file)}`);
            return new SettingsStore(options, builtInValues(schema), starter);
        }
        log.info(`settings: ${displayPath(file)}`);
        for (const problem of loaded.problems) {
            log.warn(problem.message);
        }
        return new SettingsStore(options, loaded.values, loaded.text);
    }

    /** Every setting's description, in the file's order (`GET /api/v0/settings/schema`). */
    get schema(): readonly SettingInfo[] {
        return this.#schema.settings;
    }

    /** Every setting's value, by name (`GET /api/v0/settings`). */
    values(): SettingValues {
        return Object.fromEntries(this.#values);
    }

    /** The values of the settings in `sections`, by name: one part's settings, for `settings.init`. */
    valuesOf(sections: ReadonlySet<string>): SettingValues {
        return Object.fromEntries(
            [...this.#values].filter(([name]) => sections.has(splitName(name).section)),
        );
    }

    /** What's wrong with `changes` by the schema, or nothing: see `change`. Checks at once. */
    check(changes: SettingValues): string | undefined {
        const checked = withChanges(this.#values, changes, this.#schema);
        return 'errors' in checked ? checked.errors.join('; ') : undefined;
    }

    /**
     * Changes settings: checks `changes` against the schema, has them applied, then keeps the
     * values that came back and saves them soon. Rejects with `SettingsRefused` (nothing changes)
     * when any change is invalid, or with `apply`'s error when it fails.
     */
    async change(changes: SettingValues): Promise<SettingValues> {
        const problem = this.check(changes);
        if (problem !== undefined) {
            throw new SettingsRefused(problem);
        }
        const applied = await this.#options.apply(changes);
        this.record(applied);
        return applied;
    }

    /**
     * Records values a part now holds (after a change, or as it started), keeping only settings
     * in the schema, and saves them soon if any changed.
     */
    record(values: SettingValues): void {
        let changed = false;
        for (const [name, value] of Object.entries(values)) {
            const current = this.#values.get(name);
            if (current !== undefined && !sameValue(current, value)) {
                this.#values.set(name, value);
                changed = true;
            }
        }
        if (changed) {
            clearTimeout(this.#saveTimer);
            this.#saveTimer = setTimeout(
                () => void this.flush(),
                this.#options.saveDelayMs ?? saveDelayMs,
            );
        }
    }

    /** Saves now if a save is waiting; resolves once the file is written (or the save failed). */
    flush(): Promise<void> {
        if (this.#saveTimer === undefined) {
            return this.#saving;
        }
        clearTimeout(this.#saveTimer);
        this.#saveTimer = undefined;
        this.#saving = this.#saving.then(() => this.#save());
        return this.#saving;
    }

    /** Writes the file, logging where an edited one was kept and any failure. */
    async #save(): Promise<void> {
        const { file, log } = this.#options;
        if (this.#options.schema === undefined) {
            return;
        }
        const saved = await saveSettings(file, this.#values, this.#schema, this.#lastKnown);
        if ('error' in saved) {
            log.error(`settings not saved: ${saved.error}`);
            return;
        }
        if (saved.backup !== undefined) {
            log.warn(
                `${displayPath(file)} had changed outside piano-lab; kept it as ${displayPath(saved.backup)}`,
            );
        }
        this.#lastKnown = saved.text;
    }
}
