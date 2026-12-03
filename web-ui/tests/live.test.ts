// The link to piano-lab, with a stand-in WebSocket and fetch: events reach the store (checked
// first), commands go out, and a dropped link is reopened.

import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import { Live, firstRetryMs } from '../src/live.ts';
import { createPianoStore } from '../src/store.ts';

/** A WebSocket the test drives. */
class FakeSocket extends EventTarget {
    readyState: number = WebSocket.CONNECTING;
    readonly sent: unknown[] = [];
    readonly url: string;

    constructor(url: string) {
        super();
        this.url = url;
    }

    send(data: string): void {
        this.sent.push(JSON.parse(data));
    }

    close(): void {
        this.drop();
    }

    open(): void {
        this.readyState = WebSocket.OPEN;
        this.dispatchEvent(new Event('open'));
    }

    receive(message: unknown): void {
        const data = typeof message === 'string' ? message : JSON.stringify(message);
        this.dispatchEvent(new MessageEvent('message', { data }));
    }

    drop(): void {
        this.readyState = WebSocket.CLOSED;
        this.dispatchEvent(new Event('close'));
    }
}

/** Whether piano-lab answers that this page must pair first. */
let unpaired = false;

/** A fetch that answers who this page is, and the schema, presets and devices requests. */
function fakeFetch() {
    return vi.fn<typeof fetch>(async (url) => {
        const path = String(url);
        if (path.endsWith('/client')) {
            return unpaired
                ? new Response(
                      JSON.stringify({
                          error: { code: 'not-paired', message: 'pair this device first' },
                      }),
                      { status: 401 },
                  )
                : new Response(JSON.stringify({ thisComputer: true }), { status: 200 });
        }
        const body =
            path.endsWith('/settings/schema') || path.endsWith('/settings/presets')
                ? []
                : {
                      audio: [{ type: 'Windows Audio', outputs: ['Speakers'] }],
                      midi: ['Digital Piano'],
                  };
        return new Response(JSON.stringify(body), { status: 200 });
    });
}

let sockets: FakeSocket[] = [];
let fetched: ReturnType<typeof fakeFetch>;
let store = createPianoStore();
let live: Live;

beforeEach(async () => {
    unpaired = false;
    sockets = [];
    store = createPianoStore();
    live = new Live({
        store,
        origin: 'http://localhost:4440',
        openSocket: (url) => {
            const socket = new FakeSocket(url);
            sockets.push(socket);
            return socket as unknown as WebSocket;
        },
        fetch: (fetched = fakeFetch()),
    });
    live.start();
    // It asks who this page is before opening the WebSocket.
    await vi.waitFor(() => {
        if (sockets.length !== 1) throw new Error('no WebSocket yet');
    });
});

afterEach(() => {
    live.stop();
    vi.useRealTimers();
});

describe('the link to piano-lab', () => {
    it('opens the live WebSocket and reads the devices', async () => {
        expect(sockets[0]?.url).toBe('ws://localhost:4440/api/v0/live');
        expect(store.getState().connection).toBe('connecting');
        sockets[0]?.open();
        expect(store.getState().connection).toBe('open');
        await vi.waitFor(() => expect(store.getState().devices?.midi).toEqual(['Digital Piano']));
    });

    it('puts events in the store', () => {
        const socket = sockets[0];
        socket?.open();
        socket?.receive({ type: 'service', state: 'running' });
        socket?.receive({ type: 'settings', values: { 'string.gain': 0.5 } });
        socket?.receive({ type: 'keys', keys: [60, 64] });
        socket?.receive({ type: 'played', notes: [{ key: 60, velocity: 0.5 }] });
        socket?.receive({ type: 'pedal', down: true });
        socket?.receive({ type: 'load', peak: 0.04, average: 0.02 });
        socket?.receive({ type: 'devices', devices: { audio: [], midi: ['Pads'] } });
        socket?.receive({
            type: 'log',
            level: 'warning',
            message: 'no MIDI inputs found',
            at: 5,
            problem: true,
        });
        socket?.receive({
            type: 'problems',
            problems: [{ level: 'warning', message: 'no MIDI inputs found' }],
        });
        socket?.receive({ type: 'error', message: 'string.gain: 7 is out of range' });
        const state = store.getState();
        expect(state.service).toBe('running');
        expect(state.settings).toEqual({ 'string.gain': 0.5 });
        expect(state.heldKeys).toEqual({ 60: true, 64: true });
        expect(state.played).toMatchObject([{ key: 60, velocity: 0.5 }]);
        expect(state.pedal).toBe(true);
        expect(state.load).toEqual({ peak: 0.04, average: 0.02 });
        expect(state.devices).toEqual({ audio: [], midi: ['Pads'] });
        expect(state.problems).toEqual([{ level: 'warning', message: 'no MIDI inputs found' }]);
        expect(state.logIds.map((id) => state.logById[id]?.message)).toEqual([
            'no MIDI inputs found',
            'string.gain: 7 is out of range',
        ]);
        expect(state.logById[state.logIds[0] ?? 0]).toMatchObject({ at: 5, problem: true });
    });

    it('logs messages that don’t match the web API, and uses nothing from them', () => {
        const socket = sockets[0];
        socket?.open();
        socket?.receive('not json');
        socket?.receive({ type: 'keys', keys: 'all of them' });
        const state = store.getState();
        expect(state.heldKeys).toEqual({});
        expect(state.logIds).toHaveLength(2);
        expect(state.logById[state.logIds[1] ?? 0]?.message).toContain('/keys');
    });

    it('sends commands while open, and nothing while not', () => {
        const socket = sockets[0];
        expect(live.send({ type: 'note.on', key: 60, velocity: 1 })).toBe(false);
        socket?.open();
        expect(live.send({ type: 'note.on', key: 60, velocity: 1 })).toBe(true);
        expect(live.setSettings({ 'string.gain': 0.3 })).toBe(true);
        expect(socket?.sent).toEqual([
            { type: 'note.on', key: 60, velocity: 1 },
            { type: 'settings.set', values: { 'string.gain': 0.3 } },
        ]);
    });

    it('keeps a devices event over a device list read before it', async () => {
        const socket = sockets[0];
        socket?.open(); // starts reading the devices
        socket?.receive({ type: 'devices', devices: { audio: [], midi: ['Pads'] } });
        // Who this page is, then the schema, the presets and the devices.
        await vi.waitFor(() => expect(fetched).toHaveBeenCalledTimes(4));
        await new Promise((resolve) => setTimeout(resolve, 20)); // the read's answer has landed
        expect(store.getState().devices).toEqual({ audio: [], midi: ['Pads'] });
    });

    it('reads the devices once per connection, and again when the audio service restarts', async () => {
        const socket = sockets[0];
        socket?.open();
        socket?.receive({ type: 'service', state: 'running' });
        await vi.waitFor(() => expect(store.getState().devices).toBeDefined());
        // Who this page is, then one read each of the schema, the presets and the devices:
        // opening the link did it.
        expect(fetched).toHaveBeenCalledTimes(4);
        socket?.receive({ type: 'service', state: 'restarting' });
        socket?.receive({ type: 'service', state: 'running' });
        expect(fetched).toHaveBeenCalledTimes(7);
    });

    it('keeps the page’s own log lines over a reconnection, while piano-lab resends its own', async () => {
        vi.useFakeTimers();
        sockets[0]?.open();
        sockets[0]?.receive({
            type: 'log',
            level: 'warning',
            message: 'no MIDI inputs found',
            at: 1,
            problem: true,
        });
        sockets[0]?.receive({ type: 'error', message: 'string.gain: 7 is out of range' });
        sockets[0]?.drop();
        await vi.advanceTimersByTimeAsync(firstRetryMs);
        sockets[1]?.open();
        sockets[1]?.receive({
            type: 'log',
            level: 'warning',
            message: 'no MIDI inputs found',
            at: 1,
            problem: true,
        });
        const state = store.getState();
        expect(state.logIds.map((id) => state.logById[id]?.message)).toEqual([
            'string.gain: 7 is out of range',
            'no MIDI inputs found',
        ]);
    });

    it('reopens a dropped link, waiting longer each time it fails', async () => {
        vi.useFakeTimers();
        sockets[0]?.open();
        sockets[0]?.receive({ type: 'keys', keys: [60] });
        sockets[0]?.drop();
        expect(store.getState().connection).toBe('connecting');
        expect(store.getState().heldKeys).toEqual({});

        await vi.advanceTimersByTimeAsync(firstRetryMs);
        expect(sockets).toHaveLength(2);
        sockets[1]?.drop();
        await vi.advanceTimersByTimeAsync(firstRetryMs);
        expect(sockets).toHaveLength(2);
        await vi.advanceTimersByTimeAsync(firstRetryMs);
        expect(sockets).toHaveLength(3);

        sockets[2]?.open();
        expect(store.getState().connection).toBe('open');
    });

    it('says who this page is', () => {
        expect(store.getState().client).toEqual({ thisComputer: true });
    });

    it('opens no link for a device that must pair, and opens one once it has', async () => {
        live.stop();
        unpaired = true;
        sockets = [];
        store = createPianoStore();
        live = new Live({
            store,
            origin: 'http://192.168.1.23:4440',
            openSocket: (url) => {
                const socket = new FakeSocket(url);
                sockets.push(socket);
                return socket as unknown as WebSocket;
            },
            fetch: fakeFetch(),
        });
        live.start();
        await vi.waitFor(() => expect(store.getState().client).toBe('unpaired'));
        expect(sockets).toEqual([]);

        unpaired = false;
        live.start();
        await vi.waitFor(() => expect(sockets).toHaveLength(1));
        expect(store.getState().client).toEqual({ thisComputer: true });
    });

    it('finds out, when the link drops, that this device was unpaired', async () => {
        vi.useFakeTimers();
        sockets[0]?.open();
        unpaired = true;
        sockets[0]?.drop();
        await vi.advanceTimersByTimeAsync(firstRetryMs);
        expect(store.getState().client).toBe('unpaired');
        await vi.advanceTimersByTimeAsync(10 * firstRetryMs);
        expect(sockets).toHaveLength(1);
    });
});
