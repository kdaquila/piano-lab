// The settings for `piano-lab render`: read with the settings layer and handed to the audio
// service's renderer on its stdin (`piano-lab-audio render --settings-stdin`), so the renderer
// never reads the file.

import type { SettingValues } from '@piano-lab/web-api';
import { displayPath, loadSettings, pendingSuffix, readPendingSave } from './files.ts';
import { combineSchemas, type SettingsSchema } from './schema.ts';
import { serverSchema } from './server-schema.ts';

/** What the renderer is given: `RenderSettings` in the audio service's pipe library. */
export interface RenderSettings {
    /** Where they came from, for the render's summary; empty for the built-in settings. */
    source: string;
    /** Every setting, by name. */
    values: SettingValues;
    /** Problems with the settings file that matter to a render, reported with the render's own. */
    warnings: string[];
}

/**
 * The settings to render with: those of `chosen` (the `--settings` file) if given, or else of
 * `installFile` (the install folder's `settings.toml`) if it exists, or else the built-in ones.
 *
 * The file is read with every part's schema (`audioSchema` and the web server's), but only the
 * audio service's settings are passed on, and only problems a render cares about are kept: those
 * in the piano's sections, and in the file as a whole, but not in the device sections (`[audio]`,
 * `[midi]`) or the web server's (`[server]`). An install file that can't be
 * read is a warning, and the built-in settings are used. Returns an error only when the `chosen`
 * file can't be read or isn't TOML.
 *
 * When the install file's last save was cut off (see `writeSafely`), its settings are read from
 * the copy that save left; the next start of piano-lab finishes it. A render never writes.
 */
export async function renderSettings(
    chosen: string | undefined,
    installFile: string,
    audioSchema: SettingsSchema,
): Promise<RenderSettings | { error: string }> {
    const schema = combineSchemas(serverSchema, audioSchema);
    const builtIn = (warnings: string[]): RenderSettings => ({
        source: '',
        values: Object.fromEntries(
            audioSchema.settings.map((info) => [info.name, info.defaultValue]),
        ),
        warnings,
    });
    const cutOff = chosen === undefined ? await readPendingSave(installFile, schema) : undefined;
    const file = cutOff === undefined ? (chosen ?? installFile) : installFile + pendingSuffix;
    const loaded = cutOff?.loaded ?? (await loadSettings(file, schema));
    if ('error' in loaded) {
        if (chosen !== undefined) {
            return { error: `--settings: ${loaded.error}` };
        }
        return loaded.missing
            ? builtIn([])
            : builtIn([`${loaded.error}; using the built-in settings`]);
    }
    const rendered = new Set(audioSchema.sections.filter((s) => !s.devices).map((s) => s.name));
    const audioSettings = new Set(audioSchema.settings.map((info) => info.name));
    return {
        source: displayPath(file),
        values: Object.fromEntries([...loaded.values].filter(([name]) => audioSettings.has(name))),
        // A problem in the file as a whole has no section ('').
        warnings: loaded.problems
            .filter((problem) => problem.section === '' || rendered.has(problem.section))
            .map((problem) => problem.message),
    };
}
