// Pairing on its own: codes, the lock after wrong codes, tokens, and the paired devices file.

import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { afterEach, describe, expect, it, vi } from 'vitest';
import {
    Pairing,
    codeLifetimeMs,
    lastSeenStepMs,
    pairedDevicesFileName,
    wrongCodeLimit,
} from '../src/pairing.ts';
import { pendingEnd, pendingSuffix } from '../src/settings/files.ts';

const log = { info: () => {}, warn: () => {}, error: vi.fn<(message: string) => void>() };
const folders: string[] = [];

/** A new folder for a paired devices file, and the file's path. */
function newFile(): string {
    const folder = mkdtempSync(join(tmpdir(), 'piano-lab-pairing-'));
    folders.push(folder);
    return join(folder, pairedDevicesFileName);
}

afterEach(() => {
    for (const folder of folders.splice(0)) {
        rmSync(folder, { recursive: true, force: true });
    }
    log.error.mockClear();
});

/** A clock tests move by hand. */
function clock(start = 1_800_000_000_000) {
    let now = start;
    return { now: () => now, advance: (ms: number) => (now += ms) };
}

/** A code that isn't `code`. */
function otherThan(code: string): string {
    return code === '00000000' ? '00000001' : '00000000';
}

describe('pairing codes', () => {
    it('are 8 random digits, good for 5 minutes', async () => {
        const time = clock();
        const pairing = await Pairing.open({ log, now: time.now });
        const codes = new Set<string>();
        for (let i = 0; i < 20; i++) {
            const { code, expiresAt } = pairing.newCode();
            expect(code).toMatch(/^[0-9]{8}$/);
            expect(expiresAt).toBe(time.now() + codeLifetimeMs);
            codes.add(code);
        }
        expect(codes.size).toBeGreaterThan(15);
    });

    it('pair a device once', async () => {
        const pairing = await Pairing.open({ log });
        const { code } = pairing.newCode();
        const result = await pairing.pair(code, '  Chrome on Android ');
        expect('paired' in result).toBe(true);
        if (!('paired' in result)) return;
        expect(result.paired.token).toMatch(/^[A-Za-z0-9_-]{43}$/);
        expect(result.paired.device.name).toBe('Chrome on Android');
        expect(pairing.devices()).toEqual([result.paired.device]);
        // Used up.
        expect(await pairing.pair(code, 'again')).toEqual({ refused: 'wrong-code' });
    });

    it("don't work once they've expired", async () => {
        const time = clock();
        const pairing = await Pairing.open({ log, now: time.now });
        const { code } = pairing.newCode();
        time.advance(codeLifetimeMs);
        expect(await pairing.pair(code, 'phone')).toEqual({ refused: 'wrong-code' });
    });

    it('stop working when a new one is asked for', async () => {
        const pairing = await Pairing.open({ log });
        const first = pairing.newCode().code;
        let second = pairing.newCode().code;
        // (One in a hundred million: the same code twice.)
        while (second === first) second = pairing.newCode().code;
        expect(await pairing.pair(first, 'phone')).toEqual({ refused: 'wrong-code' });
        expect('paired' in (await pairing.pair(second, 'phone'))).toBe(true);
    });

    it('are refused, even the right one, after 10 wrong ones, until a new one is asked for', async () => {
        const pairing = await Pairing.open({ log });
        const { code } = pairing.newCode();
        for (let i = 0; i < wrongCodeLimit; i++) {
            expect(await pairing.pair(otherThan(code), 'guess')).toEqual({ refused: 'wrong-code' });
        }
        expect(pairing.locked).toBe(true);
        expect(await pairing.pair(code, 'phone')).toEqual({ refused: 'pairing-locked' });

        const next = pairing.newCode().code;
        expect(pairing.locked).toBe(false);
        expect('paired' in (await pairing.pair(next, 'phone'))).toBe(true);
    });

    it('count guesses with no code shown towards the lock', async () => {
        const pairing = await Pairing.open({ log });
        for (let i = 0; i < wrongCodeLimit; i++) {
            await pairing.pair('12345678', 'guess');
        }
        expect(pairing.locked).toBe(true);
    });
});

describe('tokens', () => {
    it('name their device until it is unpaired', async () => {
        const pairing = await Pairing.open({ log });
        const phone = await pairing.pair(pairing.newCode().code, 'phone');
        const tablet = await pairing.pair(pairing.newCode().code, 'tablet');
        if (!('paired' in phone) || !('paired' in tablet)) throw new Error('not paired');

        expect(pairing.deviceFor(phone.paired.token)?.name).toBe('phone');
        expect(pairing.deviceFor(tablet.paired.token)?.name).toBe('tablet');
        expect(pairing.deviceFor(undefined)).toBeUndefined();
        expect(pairing.deviceFor('')).toBeUndefined();
        expect(pairing.deviceFor(`${phone.paired.token}x`)).toBeUndefined();

        expect(await pairing.unpair(phone.paired.device.id)).toBe(true);
        expect(pairing.deviceFor(phone.paired.token)).toBeUndefined();
        expect(pairing.deviceFor(tablet.paired.token)?.name).toBe('tablet');
        expect(await pairing.unpair(phone.paired.device.id)).toBe(false);
    });

    it('mark their device as seen, to the minute', async () => {
        const time = clock();
        const pairing = await Pairing.open({ log, now: time.now });
        const result = await pairing.pair(pairing.newCode().code, 'phone');
        if (!('paired' in result)) throw new Error('not paired');
        const pairedAt = time.now();

        time.advance(lastSeenStepMs - 1);
        expect(pairing.deviceFor(result.paired.token)?.lastSeen).toBe(pairedAt);
        time.advance(1);
        expect(pairing.deviceFor(result.paired.token)?.lastSeen).toBe(time.now());
        expect(pairing.devices()[0]?.pairedAt).toBe(pairedAt);
    });
});

describe('the paired devices file', () => {
    it('keeps devices, with only a hash of their tokens, across starts', async () => {
        const file = newFile();
        const time = clock();
        const first = await Pairing.open({ file, log, now: time.now });
        const result = await first.pair(first.newCode().code, 'phone');
        if (!('paired' in result)) throw new Error('not paired');
        const text = readFileSync(file, 'utf8');
        expect(text).not.toContain(result.paired.token);
        expect(text).toContain('"tokenHash"');

        // Last seen is saved when piano-lab stops.
        time.advance(lastSeenStepMs);
        first.deviceFor(result.paired.token);
        await first.flush();

        const second = await Pairing.open({ file, log });
        expect(second.devices()).toEqual([{ ...result.paired.device, lastSeen: time.now() }]);
        expect(second.deviceFor(result.paired.token)?.id).toBe(result.paired.device.id);

        await second.unpair(result.paired.device.id);
        expect((await Pairing.open({ file, log })).devices()).toEqual([]);
    });

    it('is finished from a whole save that was cut off', async () => {
        const file = newFile();
        const first = await Pairing.open({ file, log });
        const result = await first.pair(first.newCode().code, 'phone');
        if (!('paired' in result)) throw new Error('not paired');
        // The save was cut off after writing the copy, before the file: the copy wins.
        const saved = readFileSync(file, 'utf8');
        writeFileSync(file + pendingSuffix, saved + pendingEnd);
        writeFileSync(file, '{"devices": [');
        expect((await Pairing.open({ file, log })).devices()).toHaveLength(1);
        expect(log.error).not.toHaveBeenCalled();
    });

    it("is reported, and no devices are used, when it can't be read", async () => {
        for (const text of ['not json', '{"devices": [{"id": "x"}]}', '[]', '{"devices": {}}']) {
            const file = newFile();
            writeFileSync(file, text);
            expect((await Pairing.open({ file, log })).devices()).toEqual([]);
            expect(log.error).toHaveBeenLastCalledWith(
                expect.stringContaining("isn't a paired devices file piano-lab can read"),
            );
        }
    });

    it("isn't needed: none means no devices", async () => {
        expect((await Pairing.open({ file: newFile(), log })).devices()).toEqual([]);
        expect(log.error).not.toHaveBeenCalled();
    });
});
