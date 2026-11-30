// The store: held keys and the log, kept flat and bounded.

import { describe, expect, it } from 'vitest';
import { createPianoStore, maxLogEntries, statusProblem } from '../src/store.ts';

describe('the store', () => {
    it('keeps held keys by note number, and forgets them when the link drops', () => {
        const store = createPianoStore();
        store.getState().setConnection('open');
        store.getState().setHeldKeys([60, 64, 67]);
        expect(store.getState().heldKeys).toEqual({ 60: true, 64: true, 67: true });
        store.getState().setService('running');
        store.getState().setConnection('connecting');
        expect(store.getState().heldKeys).toEqual({});
        expect(store.getState().service).toBeUndefined();
    });

    it('keeps the log by id, dropping the oldest lines past its limit', () => {
        const store = createPianoStore();
        for (let i = 0; i < maxLogEntries + 5; i++) {
            store.getState().addLog('info', `line ${i}`, i);
        }
        const { logIds, logById } = store.getState();
        expect(logIds).toHaveLength(maxLogEntries);
        expect(Object.keys(logById)).toHaveLength(maxLogEntries);
        expect(logById[logIds[0] ?? 0]?.message).toBe('line 5');
        expect(logById[logIds.at(-1) ?? 0]).toMatchObject({ level: 'info', at: maxLogEntries + 4 });
    });

    it('drops piano-lab’s own log lines on request, keeping the page’s', () => {
        const store = createPianoStore();
        store.getState().addPianoLabLog({
            level: 'warning',
            message: 'no MIDI inputs found',
            at: 1,
            problem: true,
        });
        store.getState().addLog('error', 'string.gain: 7 is out of range', 2);
        store.getState().dropPianoLabLog();
        const { logIds, logById } = store.getState();
        expect(logIds.map((id) => logById[id]?.message)).toEqual([
            'string.gain: 7 is out of range',
        ]);
    });

    it('shows a lasting problem only while it lasts', () => {
        const store = createPianoStore();
        const noMidi = { level: 'warning' as const, message: 'no MIDI inputs found' };
        store.getState().addPianoLabLog({ ...noMidi, at: 1, problem: true });
        store.getState().setProblems([noMidi]);
        expect(statusProblem(store.getState())).toEqual(noMidi);
        // A keyboard is plugged in: the problem ends, though its line stays in the log.
        store.getState().addPianoLabLog({
            level: 'info',
            message: 'MIDI input connected: Pads',
            at: 2,
            problem: false,
        });
        store.getState().setProblems([]);
        expect(statusProblem(store.getState())).toBeUndefined();
        expect(store.getState().logIds).toHaveLength(2);
    });

    it('shows the most serious lasting problem before any one-off', () => {
        const store = createPianoStore();
        store.getState().addLog('error', 'string.gain: 7 is out of range');
        store.getState().setProblems([
            { level: 'warning', message: 'no MIDI inputs found' },
            { level: 'error', message: 'no audio output found' },
        ]);
        expect(statusProblem(store.getState())?.message).toBe('no audio output found');
        store.getState().setProblems([]);
        expect(statusProblem(store.getState())?.message).toBe('string.gain: 7 is out of range');
    });

    it('shows a one-off problem until the log panel has shown it', () => {
        const store = createPianoStore();
        store.getState().addPianoLabLog({
            level: 'warning',
            message: '3 live notes were dropped',
            at: 1,
            problem: false,
        });
        store.getState().addLog('info', 'all fine');
        expect(statusProblem(store.getState())?.message).toBe('3 live notes were dropped');
        store.getState().markLogSeen();
        expect(statusProblem(store.getState())).toBeUndefined();
        store.getState().addLog('warning', 'piano-lab sent a message that isn’t JSON');
        expect(statusProblem(store.getState())?.level).toBe('warning');
    });

    it('keeps piano-lab’s seen lines seen when it sends them again on reconnecting', () => {
        const store = createPianoStore();
        const dropped = {
            level: 'warning' as const,
            message: '3 live notes were dropped',
            problem: false,
        };
        store.getState().addPianoLabLog({ ...dropped, at: 1 });
        store.getState().markLogSeen();
        store.getState().dropPianoLabLog();
        store.getState().addPianoLabLog({ ...dropped, at: 1 });
        expect(statusProblem(store.getState())).toBeUndefined();
        store.getState().addPianoLabLog({ ...dropped, at: 2 });
        expect(statusProblem(store.getState())).toBeDefined();
    });

    it('forgets the lasting problems when the link drops: piano-lab says them again', () => {
        const store = createPianoStore();
        store.getState().setConnection('open');
        store.getState().setProblems([{ level: 'warning', message: 'no MIDI inputs found' }]);
        store.getState().setConnection('connecting');
        expect(store.getState().problems).toEqual([]);
    });

    it('describes settings by name', () => {
        const store = createPianoStore();
        store.getState().setSchema([
            {
                name: 'string.gain',
                kind: 'number',
                min: 0,
                max: 1,
                unit: '',
                description: 'Peak amplitude',
                defaultValue: 0.25,
                integer: false,
                restartsDevices: false,
                startupOnly: false,
            },
        ]);
        expect(store.getState().schema['string.gain']?.max).toBe(1);
    });
});
