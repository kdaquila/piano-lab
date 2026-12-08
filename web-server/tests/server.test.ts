// The web API end to end: a real web server on a free localhost port, with the stand-in audio
// service (fake-audio-service.ts) behind it. Covers the routes, the error shape, the browser
// protections, the WebSocket and serving the web UI's files.

import { mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { request as httpRequest, type IncomingHttpHeaders } from 'node:http';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { createServer, type AddressInfo } from 'node:net';
import type { FastifyInstance } from 'fastify';
import { afterAll, beforeAll, describe, expect, it, vi } from 'vitest';
import { WebSocket } from 'ws';
import { maxMessageBytes, type Event } from '@piano-lab/web-api';
import { AudioService, AudioServiceError } from '../src/audio-service.ts';
import { LiveHub } from '../src/live.ts';
import { Pairing } from '../src/pairing.ts';
import { describeStatus, runCli } from '../src/commands.ts';
import {
    allowedHost,
    allowedOrigin,
    buildServer,
    contentSecurityPolicy,
    replyHeaders,
    type Audio,
    type Settings,
} from '../src/server.ts';
import { parseSchema, type SettingsSchema } from '../src/settings/schema.ts';
import { SettingsStore } from '../src/settings/store.ts';

const log = { info: () => {}, warn: () => {}, error: () => {} };
let app: FastifyInstance;
let audio: AudioService;
let port = 0;
let stops = 0;
/** The audio service's settings schema, as `piano-lab-audio schema` prints it. */
const schema = parseSchema(
    readFileSync(join(import.meta.dirname, 'fixtures', 'settings-schema.json'), 'utf8'),
) as SettingsSchema;
/** A folder for the settings file. */
const settingsFolder = mkdtempSync(join(tmpdir(), 'piano-lab-settings-'));
let settings: SettingsStore;
/** A stand-in for the built web UI. */
const webUi = mkdtempSync(join(tmpdir(), 'piano-lab-web-ui-'));
writeFileSync(join(webUi, 'index.html'), '<!doctype html><title>piano-lab</title>');
writeFileSync(join(webUi, 'app.js'), 'console.log(1);');

beforeAll(async () => {
    const hub = new LiveHub();
    settings = await SettingsStore.open({
        file: join(settingsFolder, 'settings.toml'),
        schema,
        log,
        apply: (changes) => audio.request('settings.set', changes),
    });
    hub.setSettings(settings.values());
    audio = new AudioService({
        command: {
            file: process.execPath,
            args: [join(import.meta.dirname, 'fake-audio-service.ts'), 'normal'],
        },
        log,
        settings: () => settings.values(),
        onEvent: (event) => hub.fromService(event),
        onStateChange: (state) => hub.setState(state),
    });
    app = await buildServer({
        audio,
        settings,
        hub,
        pairing: await Pairing.open({ log }),
        log,
        version: '9.9.9',
        onStop: () => (stops += 1),
        webUi: { folder: webUi },
    });
    await app.listen({ host: '127.0.0.1', port: 0 });
    port = (app.server.address() as AddressInfo).port;
    await audio.start();
});

afterAll(async () => {
    await audio.stop();
    await settings.flush();
    await app.close();
    rmSync(webUi, { recursive: true, force: true });
    rmSync(settingsFolder, { recursive: true, force: true });
});

/** A reply: its status and its body, parsed as JSON. */
interface Reply {
    status: number;
    body: unknown;
}

/** A reply with its headers too. */
interface FullReply extends Reply {
    headers: IncomingHttpHeaders;
}

/** Sends a request to the server with exactly these headers, and reads the reply. */
async function call(
    method: string,
    path: string,
    options: { headers?: Record<string, string>; body?: string } = {},
): Promise<Reply> {
    const { status, body } = await callFull(method, path, options);
    return { status, body };
}

/** Sends a request to the server with exactly these headers, and reads the reply and its headers. */
function callFull(
    method: string,
    path: string,
    { headers = {}, body }: { headers?: Record<string, string>; body?: string } = {},
): Promise<FullReply> {
    return new Promise((resolve, reject) => {
        const request = httpRequest(
            {
                host: '127.0.0.1',
                port,
                method,
                path,
                headers: {
                    host: `localhost:${port}`,
                    ...(body !== undefined ? { 'content-type': 'application/json' } : {}),
                    ...headers,
                },
            },
            (response) => {
                let text = '';
                response.setEncoding('utf8').on('data', (chunk: string) => (text += chunk));
                response.on('end', () =>
                    resolve({
                        status: response.statusCode ?? 0,
                        body: text === '' ? null : JSON.parse(text),
                        headers: response.headers,
                    }),
                );
            },
        );
        request.on('error', reject);
        request.end(body);
    });
}

/** Opens a WebSocket to the server, collecting the events it receives. */
async function connect(
    headers: Record<string, string> = {},
): Promise<{ socket: WebSocket; events: Event[] }> {
    const socket = new WebSocket(`ws://127.0.0.1:${port}/api/v0/live`, {
        headers: { host: `localhost:${port}`, ...headers },
    });
    const events: Event[] = [];
    socket.on('message', (data) => events.push(JSON.parse(String(data)) as Event));
    await new Promise<void>((resolve, reject) => {
        socket.once('open', () => resolve());
        socket.once('error', reject);
    });
    return { socket, events };
}

/** Resolves once `condition` holds, checking every 10 ms; fails the test after `ms`. */
async function until(condition: () => boolean, ms = 2_000): Promise<void> {
    const end = Date.now() + ms;
    while (!condition()) {
        if (Date.now() > end) throw new Error('timed out waiting');
        await new Promise((resolve) => setTimeout(resolve, 10));
    }
}

describe('the browser protections', () => {
    it('put the reply headers on every reply, refusals and errors included', async () => {
        const replies = [
            await callFull('GET', '/api/v0/status'),
            await callFull('GET', '/api/v0/nothing-here'),
            await callFull('GET', '/api/v0/status', { headers: { host: 'evil.example' } }),
            await callFull('POST', '/api/v0/settings', {
                headers: { origin: 'http://evil.example' },
                body: '{}',
            }),
            await callFull('POST', '/api/v0/settings', { body: '{"not a name": 1}' }),
            // A URL that can't be decoded, refused before any hook runs.
            await callFull('GET', '/api/v0/status%'),
        ];
        expect(replies.map((reply) => reply.status)).toEqual([200, 404, 403, 403, 400, 400]);
        expect(replies[5]?.body).toMatchObject({ error: { code: 'invalid-request' } });
        for (const reply of replies) {
            for (const [name, value] of Object.entries(replyHeaders)) {
                expect(reply.headers[name], name).toBe(value);
            }
        }
    });

    it('take only requests addressed to this computer', () => {
        for (const host of ['localhost', 'localhost:4440', '127.0.0.1:4440', '[::1]:4440']) {
            expect(allowedHost(host), host).toBe(true);
        }
        for (const host of [
            undefined,
            '',
            'evil.example',
            'localhost.evil.example',
            '127.0.0.2',
            'user@localhost',
            '0.0.0.0',
        ]) {
            expect(allowedHost(host), String(host)).toBe(false);
        }
    });

    it('take only piano-lab’s own pages as origins, or none', () => {
        expect(allowedOrigin(undefined, 4440)).toBe(true);
        for (const origin of [
            'http://localhost:4440',
            'http://127.0.0.1:4440',
            'http://[::1]:4440',
        ]) {
            expect(allowedOrigin(origin, 4440), origin).toBe(true);
        }
        for (const origin of [
            'null',
            'http://evil.example',
            'http://localhost:3000',
            'https://localhost:4440',
            'http://localhost:4440/',
            'http://localhost.evil.example:4440',
        ]) {
            expect(allowedOrigin(origin, 4440), origin).toBe(false);
        }
    });

    it('refuse other hosts (DNS rebinding) before anything runs', async () => {
        const reply = await call('GET', '/api/v0/status', {
            headers: { host: `evil.example:${port}` },
        });
        expect(reply).toEqual({
            status: 403,
            body: {
                error: { code: 'forbidden', message: 'requests must be addressed to localhost' },
            },
        });
    });

    it('refuse POSTs from other websites, but let scripts and reads through', async () => {
        const evil = { origin: 'http://evil.example' };
        const refused = await call('POST', '/api/v0/settings', {
            headers: evil,
            body: '{"string.gain":0.3}',
        });
        expect(refused.status).toBe(403);
        expect((await call('GET', '/api/v0/settings', { headers: evil })).status).toBe(200);
        const own = { origin: `http://localhost:${port}` };
        expect(
            (await call('POST', '/api/v0/settings', { headers: own, body: '{"string.gain":0.3}' }))
                .status,
        ).toBe(200);
    });

    it('refuse bodies that aren’t JSON, and oversized ones', async () => {
        const form = await call('POST', '/api/v0/settings', {
            headers: { 'content-type': 'text/plain' },
            body: '{"string.gain":0.3}',
        });
        expect(form.status).toBe(415);
        expect(form.body).toMatchObject({ error: { code: 'unsupported-media-type' } });
        // Refused on its stated length, before the body is read. (Sending a whole oversized body
        // races the refusal: the connection can close while the client is still sending.)
        const big = await call('POST', '/api/v0/settings', {
            headers: { 'content-length': String(maxMessageBytes + 1) },
            body: '{}',
        });
        expect(big.status).toBe(413);
        expect(big.body).toMatchObject({ error: { code: 'too-large' } });
    });

    it('refuse WebSocket handshakes from other websites', async () => {
        await expect(connect({ origin: 'http://evil.example' })).rejects.toThrow('403');
    });
});

describe('the requests', () => {
    it('report the status', async () => {
        const reply = await call('GET', '/api/v0/status');
        expect(reply.status).toBe(200);
        expect(reply.body).toMatchObject({
            version: '9.9.9',
            audioService: 'running',
            audio: { audioOutput: 'Speakers', recording: false },
        });
    });

    it('change settings, and refuse invalid or out-of-range ones', async () => {
        const changed = await call('POST', '/api/v0/settings', { body: '{"tuning.a4Hz":442}' });
        expect(changed.status).toBe(200);
        expect(changed.body).toMatchObject({ 'tuning.a4Hz': 442 });
        expect((await call('GET', '/api/v0/settings')).body).toMatchObject({ 'tuning.a4Hz': 442 });

        const outOfRange = await call('POST', '/api/v0/settings', {
            body: '{"string.gain":70,"string.gian":1}',
        });
        expect(outOfRange).toEqual({
            status: 422,
            body: {
                error: {
                    code: 'refused',
                    message: "string.gain: 70 is outside 0.001-10; unknown setting 'string.gian'",
                },
            },
        });

        for (const body of [
            '{"bad name":1}',
            '{"string.gain":true}',
            '[1]',
            '{"string.gain":',
            '',
        ]) {
            const reply = await call('POST', '/api/v0/settings', { body });
            expect(reply.status, body).toBe(400);
            expect(reply.body, body).toMatchObject({ error: { code: 'invalid-request' } });
        }
    });

    it('answer the settings and their schema from the settings layer', async () => {
        const values = (await call('GET', '/api/v0/settings')).body as Record<string, unknown>;
        expect(Object.keys(values).toSorted()).toEqual(
            schema.settings.map((info) => info.name).toSorted(),
        );
        expect((await call('GET', '/api/v0/settings/schema')).body).toEqual(schema.settings);
    });

    it('answer the presets from the settings layer: the pianos, each with its values', async () => {
        const presets = (await call('GET', '/api/v0/settings/presets')).body;
        expect(presets).toEqual(schema.presets);
        expect(schema.presets.map((preset) => preset.name)).toEqual([
            'concertGrand',
            'smallerGrand',
            'upright',
        ]);
        // Each sets every one of the strings' design settings and every soundboard setting, and
        // piano-lab takes it as a change.
        const boardSettings = schema.settings
            .map((info) => info.name)
            .filter((name) => name.startsWith('soundboard.'));
        expect(boardSettings.length).toBeGreaterThan(0);
        for (const preset of schema.presets) {
            expect(Object.keys(preset.values).toSorted()).toEqual(
                [
                    ...boardSettings,
                    'string.coreDiameter',
                    'string.length',
                    'string.strings',
                    'string.windingDiameter',
                    'string.woundStrings',
                    'string.youngsModulus',
                ].toSorted(),
            );
            const applied = await call('POST', '/api/v0/settings', {
                body: JSON.stringify(preset.values),
            });
            expect(applied.status, preset.name).toBe(200);
        }
    });

    it('pass on what the piano refuses, with its message', async () => {
        const refusing: Settings = {
            schema: [],
            presets: [],
            values: () => ({}),
            check: () => undefined,
            change: () =>
                Promise.reject(
                    new AudioServiceError('rejected', 'no such device: Speakers 2', -32000),
                ),
        };
        const other = await buildServer({
            audio,
            settings: refusing,
            hub: new LiveHub(),
            pairing: await Pairing.open({ log }),
            log,
            version: '9.9.9',
            onStop: () => {},
            webUi: { problem: "the web UI isn't built" },
        });
        const reply = await other.inject({
            method: 'POST',
            url: '/api/v0/settings',
            headers: { host: 'localhost', 'content-type': 'application/json' },
            payload: '{"audio.output":"Speakers 2"}',
        });
        await other.close();
        expect(reply.statusCode).toBe(422);
        expect(reply.json()).toEqual({
            error: { code: 'refused', message: 'no such device: Speakers 2' },
        });
    });

    it('answer unknown paths and methods with the error shape', async () => {
        expect(await call('GET', '/api/v0/nothing')).toEqual({
            status: 404,
            body: { error: { code: 'not-found', message: 'no GET /api/v0/nothing' } },
        });
        expect((await call('DELETE', '/api/v0/settings')).status).toBe(404);
    });

    it('refuse a body on requests that take none', async () => {
        for (const path of ['/api/v0/stop', '/api/v0/recording/start', '/api/v0/recording/stop']) {
            const reply = await call('POST', path, { body: '{"file":"take1.wav"}' });
            expect(reply.status, path).toBe(400);
            expect(reply.body, path).toMatchObject({ error: { code: 'invalid-request' } });
        }
        expect(stops).toBe(0);
    });

    it('stop piano-lab once the reply is sent, with no body or an empty one', async () => {
        expect((await call('POST', '/api/v0/stop')).status).toBe(202);
        await until(() => stops === 1);
        expect((await call('POST', '/api/v0/stop', { body: '{}' })).status).toBe(202);
        await until(() => stops === 2);
    });

    it('report an audio service that doesn’t answer in the status, rather than failing', async () => {
        const stuck: Audio = {
            state: 'running',
            request: () =>
                Promise.reject(new AudioServiceError('timeout', "the audio service didn't answer")),
            notify: () => 'unavailable',
        };
        const other = await buildServer({
            audio: stuck,
            settings,
            hub: new LiveHub(),
            pairing: await Pairing.open({ log }),
            log,
            version: '9.9.9',
            onStop: () => {},
            webUi: { problem: "the web UI isn't built" },
        });
        const reply = await other.inject({ method: 'GET', url: '/api/v0/status' });
        expect(reply.statusCode).toBe(200);
        expect(reply.json()).toEqual({ version: '9.9.9', audioService: 'running', audio: null });
        const page = await other.inject({ method: 'GET', url: '/' });
        await other.close();
        expect(page.statusCode).toBe(404);
        expect(page.json()).toMatchObject({
            error: { message: expect.stringContaining("isn't built") },
        });
    });
});

describe('the web UI', () => {
    it('is served at /, with the page protections', async () => {
        const page = await fetch(`http://localhost:${port}/`);
        expect(page.status).toBe(200);
        expect(await page.text()).toContain('<title>piano-lab</title>');
        expect(page.headers.get('content-security-policy')).toBe(contentSecurityPolicy);
        for (const [name, value] of Object.entries(replyHeaders)) {
            expect(page.headers.get(name)).toBe(value);
        }

        const script = await fetch(`http://localhost:${port}/app.js`);
        expect(script.status).toBe(200);
        expect(script.headers.get('content-type')).toContain('javascript');
    });

    it('is refused when addressed to another host name', async () => {
        const reply = await call('GET', '/', { headers: { host: 'evil.example' } });
        expect(reply.status).toBe(403);
    });

    it('leaves unknown paths to the API’s error shape', async () => {
        expect(await call('GET', '/nothing.js')).toMatchObject({
            status: 404,
            body: { error: { code: 'not-found' } },
        });
    });
});

describe('the WebSocket', () => {
    it('tells a new client the current state', async () => {
        const { socket, events } = await connect();
        await until(() => events.length >= 5);
        expect(events[0]).toEqual({ type: 'service', state: 'running' });
        expect(events[1]).toMatchObject({
            type: 'settings',
            values: { 'string.gain': expect.any(Number) },
        });
        expect(events[2]).toEqual({ type: 'keys', keys: [] });
        expect(events[3]).toEqual({ type: 'pedal', down: false });
        expect(events[4]).toEqual({ type: 'problems', problems: [] });
        // Then the recent log lines, so it hears about problems from before it connected.
        await until(() => events.some((e) => e.type === 'log'));
        expect(events.find((e) => e.type === 'log')).toEqual({
            type: 'log',
            level: 'info',
            message: 'starting',
            at: expect.any(Number),
            problem: false,
        });
        socket.close();
    });

    it('plays notes, and sends changes to every client', async () => {
        const first = await connect();
        const second = await connect();
        first.socket.send(JSON.stringify({ type: 'note.on', key: 60, velocity: 0.7 }));
        await until(() => second.events.some((e) => e.type === 'keys' && e.keys.includes(60)));
        expect(second.events).toContainEqual({
            type: 'played',
            notes: [{ key: 60, velocity: 0.7 }],
        });
        first.socket.send(JSON.stringify({ type: 'pedal', down: true }));
        await until(() => second.events.some((e) => e.type === 'pedal' && e.down));

        first.socket.send(JSON.stringify({ type: 'settings.set', values: { 'string.gain': 0.4 } }));
        await until(() =>
            second.events.some((e) => e.type === 'settings' && e.values['string.gain'] === 0.4),
        );
        // The sender hears about its own change the same way.
        await expect
            .poll(() =>
                first.events.some((e) => e.type === 'settings' && e.values['string.gain'] === 0.4),
            )
            .toBe(true);
        first.socket.close();
        second.socket.close();
    });

    it('answers bad or refused commands with an error to that client only', async () => {
        const sender = await connect();
        const other = await connect();
        for (const text of [
            'nope',
            '{"type":"note.on","key":200,"velocity":1}',
            '{"type":"mystery"}',
        ]) {
            sender.socket.send(text);
        }
        sender.socket.send(JSON.stringify({ type: 'settings.set', values: { 'string.gain': 70 } }));
        await until(() => sender.events.filter((e) => e.type === 'error').length === 4);
        expect(sender.events.findLast((e) => e.type === 'error')).toEqual({
            type: 'error',
            message: 'string.gain: 70 is outside 0.001-10',
        });
        expect(other.events.some((e) => e.type === 'error')).toBe(false);
        sender.socket.close();
        other.socket.close();
    });
});

describe('the live hub', () => {
    it('passes a change in the devices plugged in to every client', () => {
        const hub = new LiveHub();
        const sent: string[][] = [[], []];
        for (const into of sent) {
            hub.add({ bufferedAmount: 0, send: (data) => into.push(data) });
        }
        const devices = {
            audio: [{ type: 'Windows Audio', outputs: ['Speakers'] }],
            midi: ['Pads'],
        };
        hub.fromService({ event: 'devices', params: devices });
        for (const into of sent) {
            expect(JSON.parse(into.at(-1) ?? '')).toEqual({ type: 'devices', devices });
        }
    });

    it('passes the load on to every client', () => {
        const hub = new LiveHub();
        const sent: string[][] = [[], []];
        for (const into of sent) {
            hub.add({ bufferedAmount: 0, send: (data) => into.push(data) });
        }
        hub.fromService({ event: 'load', params: { peak: 0.04, average: 0.02 } });
        for (const into of sent) {
            expect(JSON.parse(into.at(-1) ?? '')).toEqual({
                type: 'load',
                peak: 0.04,
                average: 0.02,
            });
        }
    });

    it('keeps the lasting problems, tells new clients, and forgets them when the service stops', () => {
        const hub = new LiveHub();
        hub.setState('running');
        const first: string[] = [];
        hub.add({ bufferedAmount: 0, send: (data) => first.push(data) });
        const events = (into: string[]) => into.map((data) => JSON.parse(data) as Event);
        const problems = [{ level: 'warning' as const, message: 'no MIDI inputs found' }];

        hub.fromService({ event: 'problems', params: { problems } });
        expect(events(first).at(-1)).toEqual({ type: 'problems', problems });
        // The same list again changes nothing, so it isn't sent again.
        const count = first.length;
        hub.fromService({ event: 'problems', params: { problems: [...problems] } });
        expect(first).toHaveLength(count);

        const second: string[] = [];
        hub.add({ bufferedAmount: 0, send: (data) => second.push(data) });
        expect(events(second)).toContainEqual({ type: 'problems', problems });

        // A restarting audio service has no devices open, so none of their problems.
        hub.setState('restarting');
        expect(events(first).at(-1)).toEqual({ type: 'problems', problems: [] });
    });

    it('passes on the soundboard and its modes, and tells new clients the latest', () => {
        const hub = new LiveHub();
        const first: string[] = [];
        hub.add({ bufferedAmount: 0, send: (data) => first.push(data) });
        const events = (into: string[]) => into.map((data) => JSON.parse(data) as Event);
        const soundboard = {
            outline: [
                { x: 0, y: 0 },
                { x: 1, y: 0 },
                { x: 0, y: 1 },
            ],
            outlineCrosses: false,
            ribs: [],
            ribWidth: 0.025,
            keys: [],
        };
        const solving = {
            state: 'solving' as const,
            cutoff: 0,
            upTo: 0,
            count: 0,
            lowest: [],
            seconds: 0,
        };
        const solved = {
            state: 'solved' as const,
            cutoff: 1503,
            upTo: 1503,
            count: 77,
            lowest: [82, 108],
            seconds: 3,
        };
        hub.fromService({ event: 'soundboard', params: soundboard });
        hub.fromService({ event: 'soundboardModes', params: solving });
        hub.fromService({ event: 'soundboardModes', params: solved });
        expect(events(first).slice(-3)).toEqual([
            { type: 'soundboard', soundboard },
            { type: 'soundboardModes', modes: solving },
            { type: 'soundboardModes', modes: solved },
        ]);

        const second: string[] = [];
        hub.add({ bufferedAmount: 0, send: (data) => second.push(data) });
        expect(events(second)).toContainEqual({ type: 'soundboard', soundboard });
        expect(events(second)).toContainEqual({ type: 'soundboardModes', modes: solved });
        expect(events(second)).not.toContainEqual({ type: 'soundboardModes', modes: solving });
    });

    it('passes on whether a log line says a lasting problem began', () => {
        const hub = new LiveHub();
        const sent: string[] = [];
        hub.add({ bufferedAmount: 0, send: (data) => sent.push(data) });
        hub.fromService({
            event: 'log',
            params: { level: 'warning', message: 'no MIDI inputs found', problem: true },
        });
        expect(JSON.parse(sent.at(-1) ?? '')).toMatchObject({
            type: 'log',
            message: 'no MIDI inputs found',
            problem: true,
        });
    });
});

describe('the piano-lab command', () => {
    /** Runs `piano-lab <args>` against the test server, with what it printed. */
    async function piano(...args: string[]): Promise<{ code: number; out: string; err: string }> {
        const out = vi.spyOn(console, 'log').mockImplementation(() => {});
        const err = vi.spyOn(console, 'error').mockImplementation(() => {});
        try {
            const code = await runCli(args, port);
            const text = (spy: typeof out) =>
                spy.mock.calls.map((printed) => printed.join(' ')).join('\n');
            return { code, out: text(out), err: text(err) };
        } finally {
            out.mockRestore();
            err.mockRestore();
        }
    }

    it('shows the status', async () => {
        expect(await piano('status')).toEqual({
            code: 0,
            out: [
                'piano-lab 9.9.9: the audio service is running',
                'audio: Speakers (Windows Audio), 48000 Hz, 480-sample blocks',
                'MIDI: no inputs open',
                'recording: no',
                'load: 0% at its busiest, 0% on average, over the last second',
                'glitches: 0 late blocks',
            ].join('\n'),
            err: '',
        });
        expect(describeStatus({ version: '1.0.0', audioService: 'running', audio: null })).toBe(
            "piano-lab 1.0.0: the audio service is running\naudio: the audio service didn't answer; it may be stuck",
        );
        expect(describeStatus({ version: '1.0.0', audioService: 'restarting', audio: null })).toBe(
            'piano-lab 1.0.0: the audio service is restarting',
        );
    });

    it('stops piano-lab', async () => {
        const before = stops;
        expect(await piano('stop')).toMatchObject({ code: 0, out: 'piano-lab is stopping' });
        await until(() => stops === before + 1);
    });

    it('says when piano-lab isn’t running', async () => {
        // A port that was free a moment ago: nothing answers there.
        const probe = createServer();
        await new Promise<void>((resolve) => probe.listen(0, '127.0.0.1', resolve));
        const free = (probe.address() as AddressInfo).port;
        await new Promise((resolve) => probe.close(resolve));

        const err = vi.spyOn(console, 'error').mockImplementation(() => {});
        const out = vi.spyOn(console, 'log').mockImplementation(() => {});
        try {
            expect(await runCli(['status'], free)).toBe(1);
            expect(err).toHaveBeenCalledWith("piano-lab isn't running");
            expect(await runCli(['stop'], free)).toBe(0);
            expect(out).toHaveBeenCalledWith("piano-lab isn't running");
        } finally {
            err.mockRestore();
            out.mockRestore();
        }
    });

    it('refuses unknown commands and stray arguments', async () => {
        expect(await piano('bogus')).toMatchObject({
            code: 1,
            err: expect.stringContaining("unknown command 'bogus'"),
        });
        expect(await piano('status', 'now')).toMatchObject({
            code: 1,
            err: expect.stringContaining("'status' takes no arguments"),
        });
        expect(await piano('help')).toMatchObject({
            code: 0,
            out: expect.stringContaining('usage: piano-lab'),
        });
    });
});
