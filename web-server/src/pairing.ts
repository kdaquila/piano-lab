// Pairing: how devices on the network get in (docs/security.md, T10–T12). This computer asks for
// a short-lived code; a device that sends it back gets a long random token, which it then sends
// with every request. Tokens are kept only as hashes, with each device's name, in a file in the
// install folder, and last until the device is unpaired.

import { createHash, randomBytes, randomInt, timingSafeEqual } from 'node:crypto';
import { readFile } from 'node:fs/promises';
import { pairingCodeDigits, type Paired, type PairedDevice } from '@piano-lab/web-api';
import { Type } from 'typebox';
import { Compile } from 'typebox/compile';
import type { Log } from './audio-service.ts';
import { displayPath, readPendingText, writeSafely } from './settings/files.ts';

/** The paired devices file's name. It lives in the install folder, next to `settings.toml`. */
export const pairedDevicesFileName = 'paired-devices.json';

/** How long a pairing code works for. */
export const codeLifetimeMs = 5 * 60_000;

/** How many wrong codes lock pairing, until a new code is asked for. */
export const wrongCodeLimit = 10;

/** How far a device's last-seen time may lag: it's saved only when it moves on by this much. */
export const lastSeenStepMs = 60_000;

/** A paired device as the file keeps it: its token only as a hash. */
const StoredDevice = Type.Object({
    id: Type.String({ minLength: 1, maxLength: 32, pattern: '^[A-Za-z0-9_-]+$' }),
    name: Type.String({ maxLength: 256 }),
    /** SHA-256 of the token, base64url. */
    tokenHash: Type.String({ pattern: '^[A-Za-z0-9_-]{43}$' }),
    pairedAt: Type.Number(),
    lastSeen: Type.Number(),
});
type StoredDevice = Type.Static<typeof StoredDevice>;

/** The paired devices file. */
const StoredFile = Type.Object({ devices: Type.Array(StoredDevice, { maxItems: 10_000 }) });
const storedFileChecker = Compile(StoredFile);

/** A paired device in memory: as stored, with its token's hash as bytes. */
interface Device extends StoredDevice {
    hash: Buffer;
}

/** Why a device wasn't paired. */
export type PairRefusal = 'wrong-code' | 'pairing-locked';

/** What `pair` did. */
export type PairResult = { paired: Paired } | { refused: PairRefusal };

/** The SHA-256 of `token`. */
function hashOf(token: string): Buffer {
    return createHash('sha256').update(token, 'utf8').digest();
}

/** What a device's entry shows: everything but its token's hash. */
function shown(device: Device): PairedDevice {
    const { id, name, pairedAt, lastSeen } = device;
    return { id, name, pairedAt, lastSeen };
}

/** What `Pairing.open` needs. */
export interface PairingOptions {
    /** The paired devices file; none keeps them in memory only (for tests). */
    file?: string;
    log: Log;
    /** The time now, in milliseconds since 1970 (tests set it). */
    now?: () => number;
}

/** Pairing codes, the lock, and the paired devices. */
export class Pairing {
    readonly #file: string | undefined;
    readonly #log: Log;
    readonly #now: () => number;
    #devices: Device[];
    #code: { code: string; expiresAt: number } | undefined;
    #wrongCodes = 0;
    /** Saves happen one at a time, in order. */
    #saving: Promise<void> = Promise.resolve();
    /** A save of last-seen times, waiting. */
    #lastSeenSave: NodeJS.Timeout | undefined;

    private constructor(options: PairingOptions, devices: Device[]) {
        this.#file = options.file;
        this.#log = options.log;
        this.#now = options.now ?? Date.now;
        this.#devices = devices;
    }

    /** Reads the paired devices file, if there is one. One that can't be read is reported, and starts empty. */
    static async open(options: PairingOptions): Promise<Pairing> {
        return new Pairing(
            options,
            options.file ? await readDevices(options.file, options.log) : [],
        );
    }

    /** A new code, replacing any before it; it also lifts the lock. */
    newCode(): { code: string; expiresAt: number } {
        const code = String(randomInt(0, 10 ** pairingCodeDigits)).padStart(pairingCodeDigits, '0');
        this.#code = { code, expiresAt: this.#now() + codeLifetimeMs };
        this.#wrongCodes = 0;
        return { ...this.#code };
    }

    /** Whether pairing is locked after too many wrong codes. */
    get locked(): boolean {
        return this.#wrongCodes >= wrongCodeLimit;
    }

    /**
     * Pairs a device called `name` if `code` is the current code, which is then used up. A wrong
     * code (or one that has expired) counts towards the lock; while locked, every code is refused.
     */
    async pair(code: string, name: string): Promise<PairResult> {
        if (this.locked) {
            return { refused: 'pairing-locked' };
        }
        const current = this.#code;
        if (current !== undefined && this.#now() >= current.expiresAt) {
            this.#code = undefined;
        }
        if (this.#code === undefined || !sameText(code, this.#code.code)) {
            this.#wrongCodes += 1;
            return { refused: 'wrong-code' };
        }
        this.#code = undefined;
        const token = randomBytes(32).toString('base64url');
        const hash = hashOf(token);
        const now = this.#now();
        const device: Device = {
            id: randomBytes(9).toString('base64url'),
            name: name.trim(),
            tokenHash: hash.toString('base64url'),
            hash,
            pairedAt: now,
            lastSeen: now,
        };
        this.#devices = [...this.#devices, device];
        await this.#save();
        return { paired: { token, device: shown(device) } };
    }

    /** The device `token` belongs to, if any; it's seen now. Compared in constant time. */
    deviceFor(token: string | undefined): PairedDevice | undefined {
        if (token === undefined || this.#devices.length === 0) {
            return undefined;
        }
        const hash = hashOf(token);
        let found: Device | undefined;
        for (const device of this.#devices) {
            // Every device is compared, so the time taken says nothing about which one matched.
            if (timingSafeEqual(hash, device.hash)) {
                found = device;
            }
        }
        if (found === undefined) {
            return undefined;
        }
        const now = this.#now();
        if (now - found.lastSeen >= lastSeenStepMs) {
            found.lastSeen = now;
            this.#lastSeenSave ??= setTimeout(() => {
                this.#lastSeenSave = undefined;
                void this.#save();
            }, lastSeenStepMs).unref();
        }
        return shown(found);
    }

    /** Every paired device, in the order they paired. */
    devices(): PairedDevice[] {
        return this.#devices.map(shown);
    }

    /** Forgets device `id`, so its token stops working. False if there's no such device. */
    async unpair(id: string): Promise<boolean> {
        const kept = this.#devices.filter((device) => device.id !== id);
        if (kept.length === this.#devices.length) {
            return false;
        }
        this.#devices = kept;
        await this.#save();
        return true;
    }

    /** Saves any change waiting (last-seen times), for stopping. */
    async flush(): Promise<void> {
        if (this.#lastSeenSave !== undefined) {
            clearTimeout(this.#lastSeenSave);
            this.#lastSeenSave = undefined;
            await this.#save();
        }
        await this.#saving;
    }

    /** Writes the devices to the file, after any save before it. A failure is logged. */
    #save(): Promise<void> {
        const file = this.#file;
        if (file === undefined) {
            return Promise.resolve();
        }
        this.#saving = this.#saving.then(async () => {
            const devices = this.#devices.map(({ hash: _hash, ...stored }) => stored);
            const failed = await writeSafely(file, `${JSON.stringify({ devices }, null, 4)}\n`);
            if (failed !== undefined) {
                this.#log.error(
                    `${failed.error}; paired devices may be forgotten when piano-lab stops`,
                );
            }
        });
        return this.#saving;
    }
}

/** Whether `a` and `b` are the same text, compared in constant time for texts of one length. */
function sameText(a: string, b: string): boolean {
    const left = Buffer.from(a, 'utf8');
    const right = Buffer.from(b, 'utf8');
    return left.length === right.length && timingSafeEqual(left, right);
}

/**
 * The devices in the file at `path`: from a save that was cut off, if there's a whole one, or the
 * file. None if there's no file; a file that can't be read is reported, and none are used.
 */
async function readDevices(path: string, log: Log): Promise<Device[]> {
    let text = await readPendingText(path);
    if (text === undefined) {
        try {
            text = await readFile(path, 'utf8');
        } catch (error) {
            if ((error as NodeJS.ErrnoException).code !== 'ENOENT') {
                log.error(
                    `couldn't read ${displayPath(path)}: ${String(error)}; devices must pair again`,
                );
            }
            return [];
        }
    }
    let value: unknown;
    try {
        value = JSON.parse(text);
    } catch {
        value = undefined;
    }
    if (!storedFileChecker.Check(value)) {
        log.error(
            `${displayPath(path)} isn't a paired devices file piano-lab can read; devices must pair again`,
        );
        return [];
    }
    return value.devices.map((device) =>
        Object.assign(device, { hash: Buffer.from(device.tokenHash, 'base64url') }),
    );
}
