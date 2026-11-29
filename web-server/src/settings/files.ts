// The settings file on disk: reading it, and saving over it without losing hand edits.

import { randomBytes } from 'node:crypto';
import { readFile, rename, rm, writeFile } from 'node:fs/promises';
import type { SettingValue } from '@piano-lab/web-api';
import { parseSettings, type Loaded } from './reading.ts';
import type { SettingsSchema } from './schema.ts';
import { settingsText } from './writing.ts';

/** The settings file's name. It lives in the install folder, next to the audio service's program. */
export const settingsFileName = 'settings.toml';

/** The name of the copy kept of a file piano-lab didn't write, before replacing it: `settings.toml.bak`. */
export const backupSuffix = '.bak';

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
 * Writes `data` (text is written as UTF-8) to `path` so that the file is always whole: to a new
 * file beside it first, which then replaces it. Returns why not, if it couldn't; then the file is
 * as it was.
 */
export async function writeAtomically(
    path: string,
    data: string | Uint8Array,
): Promise<{ error: string } | undefined> {
    const temporary = `${path}.${randomBytes(4).toString('hex')}.tmp`;
    try {
        await writeFile(temporary, data, { flag: 'wx' });
        await rename(temporary, path);
        return undefined;
    } catch (error) {
        await rm(temporary, { force: true }).catch(() => {});
        return { error: `couldn't write ${displayPath(path)}: ${String(error)}` };
    }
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
 * Writes `settingsText(values)` to `path`, atomically.
 *
 * piano-lab owns the file while it runs, but someone may still edit it. So unless the file on
 * disk is exactly `lastKnown` (the text last read from or written to it) and exactly what
 * piano-lab would write for it, it's first copied to `path` + `backupSuffix`, replacing any older
 * copy. That keeps hand edits, comments and unknown settings, which the new file drops.
 *
 * Returns why not if the file can't be read, copied or written; then it's left as it was.
 */
export async function saveSettings(
    path: string,
    values: ReadonlyMap<string, SettingValue>,
    schema: SettingsSchema,
    lastKnown: string | undefined,
): Promise<Saved | { error: string }> {
    const text = settingsText(values, schema);
    const saved: Saved = { text };
    const current = await readBytes(path);
    if ('error' in current && !current.missing) {
        return { error: `didn't save ${displayPath(path)}: ${current.error}` };
    }
    if ('bytes' in current && !isOwnFile(asText(current.bytes), lastKnown, schema)) {
        const backup = path + backupSuffix;
        // The bytes as they are, so a copy is exact even of a file that isn't UTF-8.
        const copied = await writeAtomically(backup, current.bytes);
        if (copied) {
            return {
                error: `didn't save ${displayPath(path)}: couldn't keep a copy of it first: ${copied.error}`,
            };
        }
        saved.backup = backup;
    }
    const written = await writeAtomically(path, text);
    return written ?? saved;
}
