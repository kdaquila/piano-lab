// Property-based fuzz tests for everything the web server parses (docs/security.md, T16 and the
// "Fuzz tests" section): HTTP requests, WebSocket commands, lines from the audio service, and
// settings.toml.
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
import { Pairing } from '../src/pairing.ts';
import { buildServer, type Audio } from '../src/server.ts';
import { withChanges } from '../src/settings/changes.ts';
import { parseSettings } from '../src/settings/reading.ts';
import {
    builtInValues,
    combineSchemas,
    parseSchema,
    type SettingsSchema,
} from '../src/settings/schema.ts';
import { serverSchema } from '../src/settings/server-schema.ts';
import { SettingsStore } from '../src/settings/store.ts';
import { settingsText, starterSettings } from '../src/settings/writing.ts';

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
let pairing: Pairing;
/** A folder for the settings file, which these tests never save (the stand-in changes nothing). */
const settingsFolder = mkdtempSync(join(tmpdir(), 'piano-lab-fuzz-'));

beforeAll(async () => {
    const settings = await SettingsStore.open({
        file: join(settingsFolder, 'settings.toml'),
        schema,
        log,
        apply: (changes) => audio.request('settings.set', changes),
    });
    pairing = await Pairing.open({ log });
    app = await buildServer({
        audio,
        settings,
        hub: new LiveHub(),
        pairing,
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
    fc.constantFrom('string.gain', 'string.releaseT60', 'audio.output', 'midi.inputs', 'a.b.c'),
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
    fc.record({ type: fc.constant('pedal'), down: fc.oneof(fc.boolean(), fc.jsonValue()) }),
    fc.record({ type: fc.constant('settings.set'), values: settings }),
    fc.record(
        {
            type: fc.constantFrom('note.on', 'note.off', 'pedal', 'settings.set', 'other'),
            key,
            extra: fc.jsonValue(),
        },
        { requiredKeys: [] },
    ),
    fc.jsonValue({ maxDepth: 3 }),
);

/** Pairing codes: well-formed, near misses, and anything. */
const pairingCode = fc.oneof(
    fc.stringMatching(/^[0-9]{8}$/),
    fc.stringMatching(/^[0-9]{6,10}$/),
    fc.string({ maxLength: 12 }),
);

/** Pairing and unpairing bodies: mostly well-formed, some not. */
const pairingBody = fc.oneof(
    fc.record(
        {
            code: pairingCode,
            name: fc.oneof(fc.string({ maxLength: 80 }), fc.constant('Chrome on Android')),
            extra: fc.jsonValue(),
        },
        { requiredKeys: [] },
    ),
    fc.record({ id: fc.oneof(fc.string({ maxLength: 40 }), fc.base64String()) }),
);

/** Tokens as sent: well-formed and not, as a cookie, a Bearer header, or something like them. */
const tokenHeaders = fc.record(
    {
        cookie: fc.oneof(
            fc.base64String({ maxLength: 60 }).map((token) => `piano-lab-token=${token}`),
            fc.string({ maxLength: 80 }),
        ),
        authorization: fc.oneof(
            fc.base64String({ maxLength: 60 }).map((token) => `Bearer ${token}`),
            fc.string({ maxLength: 80 }),
        ),
    },
    { requiredKeys: [] },
);

/** A request body as sent: JSON for a near-valid value, or any text at all. */
const body = fc.oneof(
    settings.map((value) => JSON.stringify(value)),
    pairingBody.map((value) => JSON.stringify(value)),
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

// --- From the network -----------------------------------------------------------------------------

describe('requests from devices on the network', () => {
    /** Where a device on the network sends from. */
    const device = '192.168.1.50';

    it("get nothing but the web UI's files and pairing until they pair, and reach nothing", async () => {
        await fc.assert(
            fc.asyncProperty(
                fc.constantFrom('GET', 'POST', 'PUT', 'DELETE', 'HEAD'),
                path,
                body,
                tokenHeaders,
                async (method, url, payload, headers) => {
                    calls.length = 0;
                    const sendsBody = method !== 'GET' && method !== 'HEAD' && payload !== '';
                    const reply = await app.inject({
                        method: method as 'GET',
                        url,
                        remoteAddress: device,
                        headers: {
                            ...headers,
                            ...(sendsBody ? { 'content-type': 'application/json' } : {}),
                        },
                        ...(sendsBody ? { payload } : {}),
                    });
                    expect(reply.statusCode).not.toBe(500);
                    // Nothing succeeds: pairing is refused (no code has been shown), the web UI's
                    // files aren't there in this test, and everything else is 401.
                    expect(reply.statusCode, `${method} ${url}`).toBeGreaterThanOrEqual(400);
                    expect(calls).toEqual([]);
                },
            ),
            { numRuns: 500 },
        );
    });

    it('pair only with the code shown', async () => {
        await fc.assert(
            fc.asyncProperty(pairingCode, fc.boolean(), async (guess, useRight) => {
                const { code } = pairing.newCode();
                const sent = useRight ? code : guess;
                const reply = await app.inject({
                    method: 'POST',
                    url: paths.pair,
                    remoteAddress: device,
                    payload: { code: sent, name: 'fuzz' },
                });
                expect(reply.statusCode).toBe(
                    sent === code ? 200 : sent.length === 8 && /^[0-9]+$/.test(sent) ? 403 : 400,
                );
            }),
            { numRuns: 300 },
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
        case 'pedal':
            return { method: sent.type, params: { down: sent.down } };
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
                method: fc.oneof(
                    fc.constantFrom('log', 'keys', 'played', 'level', 'load', 'settings'),
                    fc.string(),
                ),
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

// --- settings.toml ---------------------------------------------------------------------------------

describe('settings files', () => {
    it('write back what they set: reading the written file gives the same settings, cleanly', () => {
        // Every part's settings, as piano-lab reads the file: the web server's, then the audio service's.
        const everyPart = combineSchemas(serverSchema, schema);
        const sectionNames = everyPart.sections.map((section) => section.name);
        const keys = [
            ...everyPart.settings.map((info) => info.name.slice(info.name.indexOf('.') + 1)),
            // The settings curves replace, read into them.
            ...everyPart.settings.flatMap((info) =>
                (info.replaces ?? []).map((name) => name.slice(name.indexOf('.') + 1)),
            ),
            'sampleRate',
            'nonsense',
        ];
        const text = fc.oneof(
            fc.string({ maxLength: 12 }).map((t) => JSON.stringify(t)),
            fc.string({ maxLength: 12 }).map((t) => `'${t.replaceAll(/['\r\n]/g, '')}'`),
            // The choices of a setting that has them (server.listen).
            fc.constantFrom('"local"', '"network"'),
        );
        const value = fc.oneof(
            fc.double().map(String),
            fc.double({ noNaN: true, noDefaultInfinity: true }).map((n) => n.toExponential()),
            fc.bigInt({ min: -(2n ** 70n), max: 2n ** 70n }).map(String),
            fc.integer({ min: 0, max: 9000 }).map(String),
            fc.constantFrom('true', 'inf', 'nan', '-0.0', '1_000', '0x10', '1979-05-27', '{}'),
            text,
            fc.array(text, { maxLength: 4 }).map((items) => `[${items.join(', ')}]`),
            // Curves, and lists that look like them.
            fc
                .array(
                    fc.oneof(
                        fc
                            .tuple(
                                fc.integer({ min: 19, max: 110 }),
                                fc.oneof(fc.double(), fc.integer({ min: 0, max: 100 })),
                            )
                            .map(([k, v]) => `[${String(k)}, ${String(v)}]`),
                        fc.constantFrom(
                            '[]',
                            '[21]',
                            '[21, 1, 2]',
                            '[21.5, 1]',
                            '["a", 1]',
                            '[[21, 1]]',
                        ),
                    ),
                    { maxLength: 34 },
                )
                .map((points) => `[${points.join(', ')}]`),
            fc.tuple(fc.constantFrom(...keys), fc.integer()).map(([k, n]) => `{ ${k} = ${n} }`),
        );
        const section = fc.constantFrom(...sectionNames, 'piano', 'audio.extra');
        const keyName = fc.constantFrom(...keys);
        const line = fc.oneof(
            { weight: 2, arbitrary: section.map((name) => `[${name}]`) },
            { weight: 6, arbitrary: fc.tuple(keyName, value).map(([k, v]) => `${k} = ${v}`) },
            {
                weight: 1,
                arbitrary: fc.tuple(section, keyName, value).map(([s, k, v]) => `${s}.${k} = ${v}`),
            },
            { weight: 1, arbitrary: fc.string({ maxLength: 20 }) },
            { weight: 1, arbitrary: fc.constantFrom('', '# a comment', '[[audio]]') },
        );
        // The starter file with every setting uncommented: a file that sets everything.
        const everything = starterSettings(everyPart).replaceAll('\n# ', '\n');
        const file = fc.oneof(
            { weight: 9, arbitrary: fc.array(line, { maxLength: 12 }).map((l) => l.join('\n')) },
            // ...cut off somewhere, with lines of its own added.
            {
                weight: 1,
                arbitrary: fc
                    .tuple(fc.nat(), fc.array(line, { maxLength: 3 }))
                    .map(([cut, more]) =>
                        [everything.slice(0, cut % everything.length), ...more].join('\n'),
                    ),
            },
        );
        let read = 0;
        fc.assert(
            fc.property(file, (given) => {
                const loaded = parseSettings(given, 'fuzz', everyPart);
                if ('error' in loaded) return;
                read += 1;
                const written = settingsText(loaded.values, everyPart);
                const again = parseSettings(written, 'fuzz (written back)', everyPart);
                expect('error' in again ? again.error : again.problems).toEqual([]);
                if ('error' in again) return;
                expect(again.values).toEqual(loaded.values);
                expect(settingsText(again.values, everyPart)).toBe(written);
            }),
            { numRuns: 3000 },
        );
        // Most inputs should be TOML, or this checks little.
        expect(read).toBeGreaterThan(300);
    });
});
