// The settings file on disk: reading it, and saving over it without losing hand edits or, if
// piano-lab or the computer stops in the middle of a save, the settings.

import { open, readFile, rm } from 'node:fs/promises';
import type { SettingValue } from '@piano-lab/web-api';
import { parseSettings, type Loaded } from './reading.ts';
import type { SettingsSchema } from './schema.ts';
import { settingsText } from './writing.ts';

/** The settings file's name. It lives in the install folder, next to the audio service's program. */
export const settingsFileName = 'settings.toml';

/** The name of the copy kept of a file piano-lab didn't write, before replacing it: `settings.toml.bak`. */
export const backupSuffix = '.bak';

/**
 * The name of the copy of a save in progress, written before the settings file itself:
 * `settings.toml.new`. It's deleted once the save is done, so finding it means a save was cut off.
 */
export const pendingSuffix = '.new';

/** A path for messages, with forward slashes (as the audio service writes them). */
export function displayPath(path: string): string {
    return path.replaceAll('\\', '/');
}

/** UTF-8, refusing bytes that aren't. */
const utf8 = new TextDecoder('utf-8', { fatal: true, ignoreBOM: true });

/** A byte-order mark, which some editors put at the start of UTF-8 files. */
const byteOrderMark = '﻿';

/** A file's bytes, or why they couldn't be read. */
async function readBytes(
    path: string,
): Promise<{ bytes: Buffer } | { error: string; missing: boolean }> {
    try {
        return { bytes: await readFile(path) };
    } catch (error) {
        const code = (error as NodeJS.ErrnoException).code;
        const reason = code === 'ENOENT' ? "it doesn't exist" : String(error);
        return {
            error: `couldn't read ${displayPath(path)}: ${reason}`,
            missing: code === 'ENOENT',
        };
    }
}

/** `bytes` as UTF-8 text, byte-order mark kept; nothing when they aren't UTF-8. */
function asText(bytes: Buffer): string | undefined {
    try {
        return utf8.decode(bytes);
    } catch {
        return undefined;
    }
}

/** What `loadSettings` found. */
export type LoadResult =
    | Loaded
    /** The file couldn't be used: it doesn't exist (`missing`), can't be read, or isn't TOML. */
    | { error: string; missing: boolean };

/**
 * Reads the settings file at `path` (see `parseSettings`). `Loaded.text` is the file's text as
 * it is on disk, byte-order mark included, so `saveSettings` can tell whether it changed since.
 */
export async function loadSettings(path: string, schema: SettingsSchema): Promise<LoadResult> {
    const read = await readBytes(path);
    if ('error' in read) {
        return read;
    }
    const onDisk = asText(read.bytes);
    if (onDisk === undefined) {
        return { error: `${displayPath(path)} isn't UTF-8 text`, missing: false };
    }
    const text = onDisk.startsWith(byteOrderMark) ? onDisk.slice(1) : onDisk;
    const loaded = parseSettings(text, displayPath(path), schema);
    if ('error' in loaded) {
        return { error: loaded.error, missing: false };
    }
    return { ...loaded, text: onDisk };
}

/**
 * Errors Windows gives for writing a file another program has open at that moment in a way that
 * doesn't allow it (a virus scan, the search indexer, an editor). They pass, so it's tried again.
 */
const fileInUse = new Set(['EPERM', 'EACCES', 'EBUSY']);

/** How long to wait before each new try of opening a file that's in use: 1.3 s in all. */
const openRetriesMs = [10, 20, 40, 80, 150, 300, 700];

/**
 * Writes `data` (text as UTF-8) to `path` in place, replacing what's there, and waits until it's
 * on the disk. Opening it is tried again for a moment while the file is in use.
 */
async function writeDurably(path: string, data: string | Uint8Array): Promise<void> {
    for (const waitMs of [...openRetriesMs, undefined]) {
        let file;
        try {
            file = await open(path, 'w');
        } catch (error) {
            const code = (error as NodeJS.ErrnoException).code;
            if (waitMs === undefined || code === undefined || !fileInUse.has(code)) throw error;
            await new Promise((resolve) => setTimeout(resolve, waitMs));
            continue;
        }
        try {
            await file.writeFile(data);
            await file.sync();
        } finally {
            await file.close();
        }
        return;
    }
}

/**
 * Writes `text` to the settings file at `path` so that a crash or power cut at any moment leaves
 * either the old settings or the new ones: first to `path` + `pendingSuffix`, then over the file
 * itself, in place, and then the copy is deleted. The copy ends with `pendingEnd`, so a copy
 * that was itself cut off can be told apart. (In place rather than renaming the copy over it,
 * since Windows refuses to replace a file that other programs are reading far more often than it
 * refuses to write one.) If it stops partway, `readPendingSave` finds the copy.
 *
 * Returns why not, if it couldn't. The copy is then left, so the save isn't lost: the next try,
 * or the next start (`readPendingSave`), finishes it.
 */
export async function writeSafely(
    path: string,
    text: string,
): Promise<{ error: string } | undefined> {
    const pending = path + pendingSuffix;
    try {
        await writeDurably(pending, text + pendingEnd);
    } catch (error) {
        await rm(pending, { force: true }).catch(() => {});
        return { error: `couldn't write ${displayPath(pending)}: ${String(error)}` };
    }
    try {
        await writeDurably(path, text);
    } catch (error) {
        return { error: `couldn't write ${displayPath(path)}: ${String(error)}` };
    }
    await rm(pending, { force: true }).catch(() => {});
    return undefined;
}

/**
 * The line that ends a whole copy of a save in progress (`writeSafely`). A copy without it was
 * cut off itself. It says nothing about the settings, so a copy written by another version of
 * piano-lab is recognised as whole too.
 */
export const pendingEnd = '\n# piano-lab: the end of a whole save\n';

/**
 * The text a save to `path` (`writeSafely`) was writing when it was cut off: the text of `path` +
 * `pendingSuffix` when that copy is whole. Nothing when there's no copy, or only one cut off itself.
 */
export async function readPendingText(path: string): Promise<string | undefined> {
    const read = await readBytes(path + pendingSuffix);
    const whole = 'bytes' in read ? asText(read.bytes) : undefined;
    return whole?.endsWith(pendingEnd) ? whole.slice(0, -pendingEnd.length) : undefined;
}

/** A save that was cut off: the text it was writing, and its settings read from it. */
export interface PendingSave {
    /** The settings file's text it was writing, as it was to be written. */
    text: string;
    /** That text read with `schema`. */
    loaded: Loaded;
}

/**
 * The save that was cut off at `path` (see `writeSafely`): the text of `path` + `pendingSuffix`
 * when that copy is whole. Nothing when there's no copy, or only one cut off itself (before the
 * settings file was touched).
 */
export async function readPendingSave(
    path: string,
    schema: SettingsSchema,
): Promise<PendingSave | undefined> {
    const text = await readPendingText(path);
    if (text === undefined) {
        return undefined;
    }
    const loaded = parseSettings(text, displayPath(path + pendingSuffix), schema);
    if ('error' in loaded) {
        return undefined;
    }
    return { text, loaded };
}

/**
 * Whether `onDisk`, the settings file's text, is the start of the save in progress, which was
 * cut off while writing the file: the copy `writeSafely` left, cut off itself or not, begins with
 * it.
 */
async function isCutOffSave(path: string, onDisk: string): Promise<boolean> {
    const read = await readBytes(path + pendingSuffix);
    const pending = 'bytes' in read ? asText(read.bytes) : undefined;
    return pending !== undefined && pending.startsWith(onDisk);
}

/** What `saveSettings` did. */
export interface Saved {
    /** What it wrote: pass it as `lastKnown` next time. */
    text: string;
    /** Where it copied the file it replaced, when that file wasn't piano-lab's own (see `saveSettings`). */
    backup?: string;
}

/**
 * Whether `text` (the file on disk) is safe to replace without a copy: exactly what piano-lab
 * last read or wrote (`lastKnown`), and exactly what it writes for the settings it holds, so
 * replacing it loses nothing.
 */
function isOwnFile(
    text: string | undefined,
    lastKnown: string | undefined,
    schema: SettingsSchema,
): boolean {
    if (text === undefined || text !== lastKnown) {
        return false;
    }
    const loaded = parseSettings(text, '', schema);
    return !('error' in loaded) && settingsText(loaded.values, schema) === text;
}

/**
 * Writes `settingsText(values)` to `path`, safely (see `saveText`).
 */
export function saveSettings(
    path: string,
    values: ReadonlyMap<string, SettingValue>,
    schema: SettingsSchema,
    lastKnown: string | undefined,
): Promise<Saved | { error: string }> {
    return saveText(path, settingsText(values, schema), schema, lastKnown);
}

/**
 * Writes `text` to `path`, safely (see `writeSafely`).
 *
 * piano-lab owns the file while it runs, but someone may still edit it. So unless the file on
 * disk is exactly `lastKnown` (the text last read from or written to it) and exactly what
 * piano-lab would write for it, it's first copied to `path` + `backupSuffix`, replacing any older
 * copy. That keeps hand edits, comments and unknown settings, which the new file drops. A file
 * that's the start of the save in progress (`readPendingSave`) is piano-lab's own save, cut off:
 * there's nothing in it to keep, so it isn't copied over an older `.bak` that may hold hand edits.
 *
 * Returns why not if the file can't be read, copied or written; then it's left as it was.
 */
export async function saveText(
    path: string,
    text: string,
    schema: SettingsSchema,
    lastKnown: string | undefined,
): Promise<Saved | { error: string }> {
    const saved: Saved = { text };
    const current = await readBytes(path);
    if ('error' in current && !current.missing) {
        return { error: `didn't save ${displayPath(path)}: ${current.error}` };
    }
    const onDisk = 'bytes' in current ? asText(current.bytes) : undefined;
    const cutOff = onDisk !== undefined && (await isCutOffSave(path, onDisk));
    if ('bytes' in current && !cutOff && !isOwnFile(onDisk, lastKnown, schema)) {
        const backup = path + backupSuffix;
        // The bytes as they are, so a copy is exact even of a file that isn't UTF-8. Written in
        // place: if this is cut off, the settings file itself hasn't been touched yet.
        try {
            await writeDurably(backup, current.bytes);
        } catch (error) {
            return {
                error: `didn't save ${displayPath(path)}: couldn't keep a copy of it first: couldn't write ${displayPath(backup)}: ${String(error)}`,
            };
        }
        saved.backup = backup;
    }
    const written = await writeSafely(path, text);
    return written ?? saved;
}
