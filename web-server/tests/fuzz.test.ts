// Property-based fuzz tests for everything the web server parses (docs/security.md, T16 and the
// "Fuzz tests" section): HTTP requests, WebSocket commands, and lines from the audio service.
// fast-check generates arbitrary and near-miss input; each property says what must hold for all
// of it: no crash and no 500, and nothing reaches the audio service that its schema didn't allow
// (the web API's for the shape, and the settings schema for names, kinds and ranges).

import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import * as fc from 'fast-check';
import type { FastifyInstance } from 'fastify';
import { Value } from 'typebox/value';
import { afterAll, beforeAll, describe, expect, it } from 'vitest';
import type { AddressInfo } from 'node:net';
import { WebSocket } from 'ws';
import {
    Command,
    ErrorReply,
    Event,
    SettingValues,
    highestMidiNote,
    lowestMidiNote,
    paths,
} from '@piano-lab/web-api';
import { LineSplitter, readMessage } from '../src/pipe.ts';
import { LiveHub } from '../src/live.ts';
import { buildServer, type Audio } from '../src/server.ts';
import { withChanges } from '../src/settings/changes.ts';
import { builtInValues, parseSchema, type SettingsSchema } from '../src/settings/schema.ts';
import { SettingsStore } from '../src/settings/store.ts';

/** The audio service's settings schema, as `piano-lab-audio schema` prints it. */
const schema = parseSchema(
    readFileSync(join(import.meta.dirname, 'fixtures', 'settings-schema.json'), 'utf8'),
) as SettingsSchema;

/** Whether the settings schema accepts `changes`, as the settings layer checks them. */
function schemaAccepts(changes: unknown): boolean {
    return (
        Value.Check(SettingValues, changes) &&
        'values' in withChanges(builtInValues(schema), changes, schema)
    );
}

/** What the stand-in audio service was asked to do. */
interface Call {
    kind: 'request' | 'notify';
    method: string;
    params: unknown;
}

const calls: Call[] = [];

/** A stand-in audio service that records every call and always succeeds. */
const audio = {
    state: 'running',
    request: (method: string, params: unknown) => {
        calls.push({ kind: 'request', method, params });
        return Promise.resolve({});
    },
    notify: (method: string, params: unknown) => {
        calls.push({ kind: 'notify', method, params });
        return 'sent';
    },
} as unknown as Audio;

const log = { info: () => {}, warn: () => {}, error: () => {} };
let app: FastifyInstance;
/** A folder for the settings file, which these tests never save (the stand-in changes nothing). */
const settingsFolder = mkdtempSync(join(tmpdir(), 'piano-lab-fuzz-'));

beforeAll(async () => {
    const settings = await SettingsStore.open({
        file: join(settingsFolder, 'settings.toml'),
        schema,
        log,
        apply: (changes) => audio.request('settings.set', changes),
    });
    app = await buildServer({
        audio,
        settings,
        hub: new LiveHub(),
        log,
        version: '9.9.9',
        onStop: () => {},
        webUi: { problem: 'not built in this test' },
    });
    await app.listen({ host: '127.0.0.1', port: 0 });
});

afterAll(async () => {
    await app.close();
    rmSync(settingsFolder, { recursive: true, force: true });
});

// --- Generators -----------------------------------------------------------------------------------

/** Keys around and inside the piano's range, and some far outside it. */
const key = fc.oneof(
    fc.integer({ min: lowestMidiNote - 2, max: highestMidiNote + 2 }),
    fc.integer(),
    fc.double(),
);

/** Setting names, valid and not. */
const settingName = fc.oneof(
    fc.constantFrom('sine.gain', 'sine.releaseT60', 'audio.output', 'midi.inputs', 'a.b.c'),
    fc.string({ maxLength: 80 }),
);

/** Setting values, valid and not. */
const settingValue = fc.oneof(
    fc.double(),
    fc.string({ maxLength: 300 }),
    fc.array(fc.string({ maxLength: 300 }), { maxLength: 70 }),
    fc.jsonValue({ maxDepth: 2 }),
);

/** Settings messages: mostly well-formed, some not. */
const settings = fc.oneof(
    fc.dictionary(settingName, settingValue, { maxKeys: 8 }),
    fc.jsonValue({ maxDepth: 3 }),
);

/** Commands near the real ones, plus arbitrary JSON. */
const command = fc.oneof(
    fc.record({ type: fc.constant('note.on'), key, velocity: fc.oneof(fc.double(), fc.string()) }),
    fc.record({ type: fc.constant('note.off'), key }),
    fc.record({ type: fc.constant('settings.set'), values: settings }),
    fc.record(
        {
            type: fc.constantFrom('note.on', 'note.off', 'settings.set', 'other'),
            key,
            extra: fc.jsonValue(),
        },
        { requiredKeys: [] },
    ),
    fc.jsonValue({ maxDepth: 3 }),
);

/** A request body as sent: JSON for a near-valid value, or any text at all. */
const body = fc.oneof(
    settings.map((value) => JSON.stringify(value)),
    fc.string({ maxLength: 200 }),
    fc.constant(''),
);

/** Request paths: the real ones, near misses, and nonsense. */
const path = fc
    .oneof(
        fc.constantFrom(...Object.values(paths)),
        fc
            .constantFrom(...Object.values(paths))
            .chain((real) => fc.string({ maxLength: 20 }).map((tail) => real + tail)),
        fc.webPath(),
    )
    .map((url) => (url.startsWith('/') ? url : `/${url}`));

// --- HTTP -----------------------------------------------------------------------------------------

describe('HTTP requests', () => {
    it('never fail with a 500, and every refusal has the error shape', async () => {
        await fc.assert(
            fc.asyncProperty(
                fc.constantFrom('GET', 'POST', 'PUT', 'DELETE', 'PATCH', 'OPTIONS', 'HEAD'),
                path,
                body,
                fc.constantFrom(
                    'application/json',
                    'text/plain',
                    'application/x-www-form-urlencoded',
                ),
                async (method, url, payload, contentType) => {
                    const sendsBody = method !== 'GET' && method !== 'HEAD' && payload !== '';
                    const reply = await app.inject({
                        method: method as 'GET',
                        url,
                        ...(sendsBody ? { payload, headers: { 'content-type': contentType } } : {}),
                    });
                    expect(reply.statusCode).not.toBe(500);
                    // Every refusal has the error shape (a HEAD reply has no body at all).
                    const shaped =
                        reply.statusCode < 400 ||
                        method === 'HEAD' ||
                        Value.Check(ErrorReply, parseJson(reply.body));
                    expect(shaped, ` ${reply.body}`).toBe(true);
                },
            ),
            { numRuns: 500 },
        );
    });

    it('pass only settings the schema accepts to the audio service', async () => {
        await fc.assert(
            fc.asyncProperty(body, async (payload) => {
                calls.length = 0;
                await app.inject({
                    method: 'POST',
                    url: paths.settings,
                    payload,
                    headers: { 'content-type': 'application/json' },
                });
                for (const call of calls) {
                    expect(call.method).toBe('settings.set');
                    expect(schemaAccepts(call.params)).toBe(true);
                }
            }),
            { numRuns: 500 },
        );
    });
});

// --- The WebSocket --------------------------------------------------------------------------------

/**
 * The probe sent after each message under test to mark where its replies end: a binary frame,
 * which piano-lab always refuses with this message. Messages under test are text, so only the
 * probe gets it.
 */
const probe = Buffer.from('probe');
const probeError = 'messages must be JSON text';

/** True when `event` is an error event saying `message`. */
function isError(event: unknown, message?: string): boolean {
    const { type, message: said } = event as { type?: unknown; message?: unknown };
    return type === 'error' && (message === undefined || said === message);
}

/** Counts the error events in `events`. */
function errorCount(events: unknown[]): number {
    return events.filter((event) => isError(event)).length;
}

/**
 * Sends `text` (when given), then the probe, and returns the events that came before the probe's
 * error: everything that answered `text`, since messages are handled in order.
 */
function exchange(socket: WebSocket, text?: string): Promise<unknown[]> {
    return new Promise((resolve) => {
        const received: unknown[] = [];
        const onMessage = (data: unknown) => {
            const event: unknown = JSON.parse(String(data));
            if (isError(event, probeError)) {
                socket.off('message', onMessage);
                resolve(received);
                return;
            }
            received.push(event);
        };
        socket.on('message', onMessage);
        if (text !== undefined) {
            socket.send(text);
        }
        socket.send(probe);
    });
}

/** What the audio service should be asked for a valid command. */
function expectedCall(sent: Command): { method: string; params: unknown } {
    switch (sent.type) {
        case 'note.on':
            return {
                method: sent.type,
                params: { key: sent.key, velocity: sent.velocity },
            };
        case 'note.off':
            return { method: sent.type, params: { key: sent.key } };
        case 'settings.set':
            return { method: sent.type, params: sent.values };
    }
}

/** `text` parsed as JSON, or undefined when it isn't. */
function parseJson(text: string): unknown {
    try {
        return JSON.parse(text);
    } catch {
        return undefined;
    }
}

describe('WebSocket commands', () => {
    it('reach the audio service only when valid, and get an error event otherwise', async () => {
        const { port } = app.server.address() as AddressInfo;
        const socket = new WebSocket(`ws://127.0.0.1:${port}${paths.live}`, {
            headers: { host: `localhost:${port}` },
        });
        await new Promise((resolve, reject) => {
            socket.once('open', resolve);
            socket.once('error', reject);
        });
        try {
            // Past the greeting events (state, settings, recent log).
            await exchange(socket);
            await fc.assert(
                fc.asyncProperty(
                    fc.oneof(
                        command.map((value) => JSON.stringify(value)),
                        fc.string(),
                    ),
                    async (text) => {
                        calls.length = 0;
                        const parsed = parseJson(text);
                        // A setting change must also pass the settings schema.
                        const valid =
                            Value.Check(Command, parsed) &&
                            (parsed.type !== 'settings.set' || schemaAccepts(parsed.values));
                        const received = await exchange(socket, text);
                        expect(received.every((event) => Value.Check(Event, event))).toBe(true);
                        expect({
                            calls: calls.map(({ method, params }) => ({ method, params })),
                            errors: errorCount(received),
                        }).toEqual({
                            calls: valid ? [expectedCall(parsed)] : [],
                            errors: valid ? 0 : 1,
                        });
                    },
                ),
                { numRuns: 300 },
            );
            expect(socket.readyState).toBe(socket.OPEN);
        } finally {
            socket.terminate();
        }
    });
});

// --- Lines from the audio service -----------------------------------------------------------------

describe('lines from the audio service', () => {
    it('are read without throwing, whatever they hold', () => {
        const envelope = fc.record(
            {
                jsonrpc: fc.oneof(fc.constant('2.0'), fc.string()),
                id: fc.oneof(fc.integer(), fc.constant(null), fc.string()),
                method: fc.oneof(fc.constantFrom('log', 'keys', 'level', 'settings'), fc.string()),
                params: fc.jsonValue({ maxDepth: 3 }),
                result: fc.jsonValue({ maxDepth: 3 }),
                error: fc.jsonValue({ maxDepth: 2 }),
            },
            { requiredKeys: [] },
        );
        fc.assert(
            fc.property(
                fc.oneof(
                    envelope.map((value) => JSON.stringify(value)),
                    fc.string(),
                ),
                (line) => {
                    const message = readMessage(line);
                    expect(['result', 'error', 'event', 'invalid']).toContain(message.kind);
                },
            ),
            { numRuns: 2000 },
        );
    });

    it('split into the same lines however the text is cut into chunks', () => {
        const maxLength = 16;
        const text = fc
            .array(fc.constantFrom('a', 'b', '\r', '\n', 'é', ' '), { maxLength: 200 })
            .map((chars) => chars.join(''));
        fc.assert(
            fc.property(text, fc.array(fc.nat(), { maxLength: 10 }), (whole, cuts) => {
                const once = new LineSplitter(maxLength).push(whole);
                const splitter = new LineSplitter(maxLength);
                const positions = [
                    ...new Set(cuts.map((cut) => cut % (whole.length + 1))),
                ].toSorted((a, b) => a - b);
                const chunked = { lines: [] as string[], dropped: 0 };
                let start = 0;
                for (const end of [...positions, whole.length]) {
                    const part = splitter.push(whole.slice(start, end));
                    chunked.lines.push(...part.lines);
                    chunked.dropped += part.dropped;
                    start = end;
                }
                expect(chunked).toEqual(once);
                for (const line of once.lines) {
                    expect(line.length).toBeLessThanOrEqual(maxLength);
                    expect(line).not.toContain('\n');
                }
            }),
            { numRuns: 2000 },
        );
    });
});
