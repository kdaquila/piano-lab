// The web server's HTTP side: the web API's routes (paths in web-api's http.ts), the WebSocket for
// live traffic, the web UI's files, and the browser protections in front of all of them. Fastify
// checks every request against its schema before our handlers run.

import fastifyStatic from '@fastify/static';
import fastifyWebsocket from '@fastify/websocket';
import { TypeBoxValidatorCompiler, type TypeBoxTypeProvider } from '@fastify/type-provider-typebox';
import { Socket } from 'node:net';
import Fastify, {
    type FastifyError,
    type FastifyInstance,
    type FastifyReply,
    type FastifyRequest,
} from 'fastify';
import { Type } from 'typebox';
import { Compile } from 'typebox/compile';
import {
    Command,
    PairRequest,
    SettingValues,
    UnpairRequest,
    errorStatus,
    maxMessageBytes,
    paths,
    tokenCookie,
    type ClientInfo,
    type ErrorCode,
    type ErrorReply,
    type NewPairingCode,
    type PairedDevice,
    type Status,
} from '@piano-lab/web-api';
import {
    AudioServiceError,
    type AudioService,
    type FailureKind,
    type Log,
    type NotifyResult,
} from './audio-service.ts';
import { publicState, send, type Client, type LiveHub } from './live.ts';
import { isLoopback } from './network.ts';
import type { Pairing } from './pairing.ts';
import { serverSections } from './settings/server-schema.ts';
import { SettingsRefused, type SettingsStore } from './settings/store.ts';

/** What the server needs of the audio service (`AudioService` fits). */
export type Audio = Pick<AudioService, 'state' | 'request' | 'notify'>;

/** What the server needs of the settings (`SettingsStore` fits). */
export type Settings = Pick<SettingsStore, 'schema' | 'presets' | 'values' | 'check' | 'change'>;

/** What the server needs of pairing (`Pairing` fits). */
export type PairingService = Pick<Pairing, 'newCode' | 'pair' | 'deviceFor' | 'devices' | 'unpair'>;

/** What `buildServer` needs. */
export interface ServerOptions {
    audio: Audio;
    settings: Settings;
    hub: LiveHub;
    pairing: PairingService;
    log: Log;
    /** piano-lab's version, for `GET /api/v0/status`. */
    version: string;
    /** Called once `POST /api/v0/stop` has been answered: piano-lab should stop. */
    onStop: () => void;
    /** The built web UI's folder, served at `/`; or why there's none, answered at `/`. */
    webUi: { folder: string } | { problem: string };
    /**
     * The addresses requests may be addressed to besides localhost: this computer's own, while
     * network mode is on; none otherwise (and by default).
     */
    ownAddresses?: () => ReadonlySet<string>;
    /**
     * This computer's IPv4 addresses for devices to reach it at, likeliest first (network.ts's
     * `addressesForDevices`); by default, those in `ownAddresses`.
     */
    addressesForDevices?: () => Promise<string[]>;
    /**
     * Whether network mode is on (the listener on every address is open); by default, whether
     * `ownAddresses` names any.
     */
    networkOn?: () => boolean;
}

/**
 * The web UI's pages may load only piano-lab's own scripts, styles (MUI writes some inline),
 * images and connections, and may not be framed by another site.
 */
export const contentSecurityPolicy = [
    "default-src 'self'",
    "script-src 'self'",
    "style-src 'self' 'unsafe-inline'",
    "img-src 'self' data:",
    "connect-src 'self'",
    "manifest-src 'self'",
    "object-src 'none'",
    "base-uri 'none'",
    "form-action 'none'",
    "frame-ancestors 'none'",
].join('; ');

/** Headers on every reply: not to be sniffed as another type, not loaded by other sites, no referrer. */
export const replyHeaders: Readonly<Record<string, string>> = {
    'x-content-type-options': 'nosniff',
    'cross-origin-resource-policy': 'same-origin',
    'referrer-policy': 'no-referrer',
};

/** The host names a request may be addressed to: this computer only (see `allowedHost`). */
const localHostNames = new Set(['localhost', '127.0.0.1', '[::1]']);

/** Whether `hostname` (as a URL gives it) is this computer: localhost, or one of `own` addresses. */
function isThisComputer(hostname: string, own: ReadonlySet<string>): boolean {
    return localHostNames.has(hostname) || own.has(hostname);
}

/**
 * True when a `Host` header names this computer: localhost, or (in network mode) one of its own
 * addresses, `own`, but never a name. Anything else may be DNS rebinding: a website whose name
 * the browser was tricked into resolving to this computer.
 */
export function allowedHost(
    host: string | undefined,
    own: ReadonlySet<string> = noAddresses,
): boolean {
    if (host === undefined) {
        return false;
    }
    try {
        const url = new URL(`http://${host}`);
        return isThisComputer(url.hostname, own) && url.pathname === '/' && url.username === '';
    } catch {
        return false;
    }
}

/** No addresses besides localhost: network mode is off. */
const noAddresses: ReadonlySet<string> = new Set();

/**
 * True when an `Origin` header is one of piano-lab's own pages on `port` (at any address `Host`
 * may name, `own` included), or there's none (a script or `curl`, not a browser page). Browsers
 * send it on every cross-site `POST` and WebSocket handshake, so other websites are refused.
 */
export function allowedOrigin(
    origin: string | undefined,
    port: number,
    own: ReadonlySet<string> = noAddresses,
): boolean {
    if (origin === undefined) {
        return true;
    }
    try {
        const url = new URL(origin);
        return (
            url.protocol === 'http:' &&
            isThisComputer(url.hostname, own) &&
            url.port === String(port) &&
            url.origin === origin
        );
    } catch {
        return false;
    }
}

/** The error reply for `code`. */
function errorReply(code: ErrorCode, message: string): ErrorReply {
    return { error: { code, message } };
}

/** The web API's error code for a failed request to the audio service. */
const failureCodes: Record<FailureKind, ErrorCode> = {
    rejected: 'refused',
    unavailable: 'unavailable',
    timeout: 'timeout',
    'invalid-reply': 'internal',
};

/** The web API's error code for one of Fastify's own errors. */
function fastifyErrorCode(error: FastifyError): ErrorCode {
    if (error.validation !== undefined) {
        return 'invalid-request';
    }
    switch (error.statusCode) {
        case 400:
            return 'invalid-request';
        case 404:
            return 'not-found';
        case 413:
            return 'too-large';
        case 415:
            return 'unsupported-media-type';
        default:
            return 'internal';
    }
}

/**
 * Whether a request comes from this computer, by its connection's address (never a header):
 * clients here are trusted without pairing (docs/security.md, T7).
 */
export function fromThisComputer(request: FastifyRequest): boolean {
    // A request injected in tests (Fastify's injectWS) has no socket at all: it's in-process.
    // (The type says there's always one.)
    const socket = request.socket as FastifyRequest['socket'] | undefined;
    if (socket === undefined) {
        return true;
    }
    // A connection that has already closed has no address: it's not known to be this computer,
    // so it isn't trusted.
    const address = socket.remoteAddress;
    return address !== undefined && isLoopback(address);
}

/** The port a request arrived on. */
function localPort(request: FastifyRequest): number {
    // Optional: a request injected in tests (Fastify's injectWS) has no socket.
    return request.socket?.localPort ?? 0;
}

/** The routes that answer devices on the network before they pair: the web UI's files, and pairing. */
const openRoutes: ReadonlySet<string> = new Set(['/', '/*', paths.pair]);

/** What decides who gets in: for clients on this computer only, never paired devices. */
const thisComputerRoutes: ReadonlySet<string> = new Set([
    paths.pairingCode,
    paths.pairedDevices,
    paths.unpair,
]);

/**
 * The first of `names` (settings) that only clients on this computer may change: the web server's
 * own, which decide who gets in (network mode).
 */
function thisComputerSetting(names: Iterable<string>): string | undefined {
    for (const name of names) {
        if (serverSections.has(name.split('.', 1)[0] ?? '')) {
            return name;
        }
    }
    return undefined;
}

/** Why a paired device can't change setting `name`. */
function onlyThisComputer(name: string): string {
    return `${name} can be changed only on the computer piano-lab runs on`;
}

/** How long a browser keeps the token cookie: 400 days, the most browsers allow. It's renewed on use. */
const tokenCookieSeconds = 400 * 24 * 60 * 60;

/** The `Set-Cookie` header that gives a browser `token`. Not `Secure`: there's no HTTPS (G4). */
function tokenCookieHeader(token: string): string {
    return `${tokenCookie}=${token}; Path=/; HttpOnly; SameSite=Strict; Max-Age=${tokenCookieSeconds}`;
}

/** The token a request carries: `Authorization: Bearer`, or else the cookie. */
function tokenOf(request: FastifyRequest): { token: string; cookie: boolean } | undefined {
    const bearer = /^Bearer +([A-Za-z0-9_-]+) *$/i.exec(request.headers.authorization ?? '')?.[1];
    if (bearer !== undefined) {
        return { token: bearer, cookie: false };
    }
    for (const part of (request.headers.cookie ?? '').split(';')) {
        const [name, value] = part.trim().split('=', 2);
        if (name === tokenCookie && value !== undefined && value !== '') {
            return { token: value, cookie: true };
        }
    }
    return undefined;
}

/** Why a pairing failed, for the device. */
const pairProblems: Record<'wrong-code' | 'pairing-locked', string> = {
    'wrong-code':
        "that code isn't right, or has expired: show a new one on the computer piano-lab runs on",
    'pairing-locked':
        'pairing is locked after too many wrong codes: show a new code on the computer piano-lab runs on',
};

/** A checker for WebSocket commands. */
const commandChecker = Compile(Command);

/** The body of a request that takes nothing: none (which Fastify checks as null), or `{}`. */
const NoBody = Type.Union([Type.Null(), Type.Object({}, { additionalProperties: false })]);

/** Why a notification wasn't sent, for the client that sent it. */
const notifyProblems: Record<Exclude<NotifyResult, 'sent'>, string> = {
    unavailable: "the audio service isn't running right now",
    busy: "the audio service isn't keeping up right now; the note was dropped",
};

/** Why notifying `result` failed, or undefined when it was sent. */
function notifyProblem(result: NotifyResult): string | undefined {
    return result === 'sent' ? undefined : notifyProblems[result];
}

/** Builds the web server (not yet listening). */
export async function buildServer(options: ServerOptions): Promise<FastifyInstance> {
    const { audio, settings, hub, pairing, log } = options;
    /** The paired device each request from the network came from, and whether by cookie. */
    const devices = new WeakMap<FastifyRequest, { device: PairedDevice; cookie: boolean }>();
    /** Each paired device's open connections, so unpairing it can close them. */
    const connections = new Map<string, Set<Socket>>();

    /** Remembers `socket` as one of device `id`'s connections, until it closes. */
    const track = (id: string, socket: unknown) => {
        // (A request injected in tests has a stand-in.)
        if (!(socket instanceof Socket)) {
            return;
        }
        let open = connections.get(id);
        if (open === undefined) {
            open = new Set();
            connections.set(id, open);
        }
        if (!open.has(socket)) {
            const set = open;
            set.add(socket);
            socket.once('close', () => {
                set.delete(socket);
                // A device with nothing open has no entry, so devices that come and go don't add up.
                if (set.size === 0 && connections.get(id) === set) {
                    connections.delete(id);
                }
            });
        }
    };
    const app = Fastify({
        logger: false,
        bodyLimit: maxMessageBytes,
        // Every route answers the same way with or without a trailing slash, and nothing else.
        routerOptions: { ignoreTrailingSlash: true },
        // A URL Fastify can't decode (e.g. `/%`) is refused before any hook runs: answer it the
        // same way as every other refusal, with the same headers. (Found by fuzz.test.ts.)
        frameworkErrors: (error, _request, reply: FastifyReply) =>
            reply
                .code(400)
                .headers(replyHeaders)
                .send(errorReply('invalid-request', error.message)),
    }).withTypeProvider<TypeBoxTypeProvider>();
    app.setValidatorCompiler(TypeBoxValidatorCompiler);
    // Bodies are JSON or nothing: other types (forms, plain text) are refused with 415.
    app.removeContentTypeParser('text/plain');

    // The browser protections, before anything else runs. (vision.md: security first.)
    app.addHook('onRequest', async (request, reply) => {
        // Every reply, refusals included: browsers mustn't guess a reply is a script or a style,
        // and other sites mustn't pull one in at all (docs/security.md, T4).
        for (const [name, value] of Object.entries(replyHeaders)) {
            reply.header(name, value);
        }
        const own = options.ownAddresses?.() ?? noAddresses;
        if (!allowedHost(request.headers.host, own)) {
            return reply
                .code(403)
                .send(
                    errorReply(
                        'forbidden',
                        own.size > 0
                            ? "requests must be addressed to localhost or this computer's own address"
                            : 'requests must be addressed to localhost',
                    ),
                );
        }
        const changes = request.method !== 'GET' && request.method !== 'HEAD';
        const websocket = request.headers.upgrade !== undefined;
        /** Refuses a WebSocket handshake for good: its socket is closed once answered. */
        const endHandshake = () => {
            if (websocket) {
                const socket = request.raw.socket;
                reply.raw.once('finish', () => socket.end());
            }
        };
        if (
            (changes || websocket) &&
            !allowedOrigin(request.headers.origin, localPort(request), own)
        ) {
            endHandshake();
            return reply
                .code(403)
                .header('connection', 'close')
                .send(errorReply('forbidden', 'requests from other websites are refused'));
        }
        if (fromThisComputer(request)) {
            return undefined;
        }
        // Devices on the network get only the web UI's files and pairing until they pair, and
        // then send their token every time (T10, T12). By the route matched, not the URL as sent,
        // so no spelling of a path gets past it.
        const route = request.routeOptions.url ?? '';
        const sent = tokenOf(request);
        const device = pairing.deviceFor(sent?.token);
        if (device === undefined) {
            if (openRoutes.has(route)) {
                return undefined;
            }
            endHandshake();
            return reply
                .code(errorStatus['not-paired'])
                .header('www-authenticate', 'Bearer')
                .header('connection', websocket ? 'close' : 'keep-alive')
                .send(errorReply('not-paired', 'pair this device with piano-lab first'));
        }
        if (thisComputerRoutes.has(route)) {
            return reply
                .code(errorStatus.forbidden)
                .send(errorReply('forbidden', 'only the computer piano-lab runs on can do that'));
        }
        devices.set(request, { device, cookie: sent?.cookie === true });
        track(device.id, request.raw.socket);
        return undefined;
    });

    app.setErrorHandler((error: FastifyError, _request, reply) => {
        if (error instanceof AudioServiceError) {
            const code = failureCodes[error.kind];
            return reply.code(errorStatus[code]).send(errorReply(code, error.message));
        }
        if (error instanceof SettingsRefused) {
            return reply.code(errorStatus.refused).send(errorReply('refused', error.message));
        }
        const code = fastifyErrorCode(error);
        if (code === 'internal') {
            log.error(`a request failed: ${error.stack ?? error.message}`);
            return reply.code(500).send(errorReply(code, 'something went wrong inside piano-lab'));
        }
        return reply.code(errorStatus[code]).send(errorReply(code, error.message));
    });
    app.setNotFoundHandler((request, reply) =>
        reply.code(404).send(errorReply('not-found', `no ${request.method} ${request.url}`)),
    );

    // --- The web UI ------------------------------------------------------------------------------

    const { webUi } = options;
    if ('folder' in webUi) {
        await app.register(fastifyStatic, {
            root: webUi.folder,
            prefix: '/',
            index: 'index.html',
            decorateReply: false,
            setHeaders: (response) => {
                response.header('content-security-policy', contentSecurityPolicy);
            },
        });
    } else {
        app.get('/', (_request, reply) =>
            reply.code(404).send(errorReply('not-found', `no web UI: ${webUi.problem}`)),
        );
    }

    // --- Requests --------------------------------------------------------------------------------

    // The status says what's wrong rather than failing: an audio service that stops or doesn't
    // answer is reported by its state, with no `audio`.
    app.get(paths.status, async (): Promise<Status> => {
        const audioStatus =
            audio.state === 'running'
                ? await audio.request('status', {}).catch((error: unknown) => {
                      if (error instanceof AudioServiceError) return null;
                      throw error;
                  })
                : null;
        return {
            version: options.version,
            audioService: publicState(audio.state),
            audio: audioStatus,
        };
    });

    app.post(paths.stop, { schema: { body: NoBody } }, async (_request, reply) => {
        reply.raw.once('finish', options.onStop);
        return reply.code(202).send({});
    });

    app.get(paths.devices, () => audio.request('devices.list', {}));
    // The settings come from the settings layer, so they're there even while the audio service
    // restarts; changes are checked there, then applied by the audio service.
    app.get(paths.settings, () => settings.values());
    app.get(paths.settingsSchema, () => settings.schema);
    app.get(paths.settingsPresets, () => settings.presets);
    app.post(paths.settings, { schema: { body: SettingValues } }, (request, reply) => {
        const notHere = devices.has(request)
            ? thisComputerSetting(Object.keys(request.body))
            : undefined;
        if (notHere !== undefined) {
            return reply
                .code(errorStatus.forbidden)
                .send(errorReply('forbidden', onlyThisComputer(notHere)));
        }
        return settings.change(request.body);
    });
    app.post(paths.recordingStart, { schema: { body: NoBody } }, () =>
        audio.request('recording.start', {}),
    );
    app.post(paths.recordingStop, { schema: { body: NoBody } }, () =>
        audio.request('recording.stop', {}),
    );

    // --- Pairing ---------------------------------------------------------------------------------

    app.get(paths.client, (request, reply): ClientInfo => {
        const from = devices.get(request);
        if (from === undefined) {
            return { thisComputer: true };
        }
        // A browser's cookie is renewed whenever its web UI asks, so it lasts while it's used.
        const sent = from.cookie ? tokenOf(request) : undefined;
        if (sent !== undefined) {
            reply.header('set-cookie', tokenCookieHeader(sent.token));
        }
        return { thisComputer: false, device: from.device };
    });

    app.post(paths.pairingCode, { schema: { body: NoBody } }, async (request, reply) => {
        const own = [...(options.ownAddresses?.() ?? noAddresses)];
        const networkOn = options.networkOn?.() ?? own.length > 0;
        if (!networkOn) {
            return reply
                .code(errorStatus.refused)
                .send(errorReply('refused', 'network mode is off: turn it on to pair a device'));
        }
        // On, but on no network right now: a code with nowhere to use it, which the web UI says.
        // The IPv4 addresses: the ones people can read and type.
        const addresses =
            (await options.addressesForDevices?.()) ??
            own.filter((address) => !address.startsWith('['));
        const port = localPort(request);
        const code: NewPairingCode = {
            ...pairing.newCode(),
            urls: addresses.map((address) => `http://${address}:${port}`),
        };
        return code;
    });

    app.post(paths.pair, { schema: { body: PairRequest } }, async (request, reply) => {
        const name = request.body.name.trim();
        if (name === '') {
            return reply
                .code(errorStatus['invalid-request'])
                .send(errorReply('invalid-request', '/name must not be only spaces'));
        }
        const result = await pairing.pair(request.body.code, name);
        if ('refused' in result) {
            return reply
                .code(errorStatus[result.refused])
                .send(errorReply(result.refused, pairProblems[result.refused]));
        }
        return reply
            .header('set-cookie', tokenCookieHeader(result.paired.token))
            .send(result.paired);
    });

    app.get(paths.pairedDevices, () => pairing.devices());

    app.post(paths.unpair, { schema: { body: UnpairRequest } }, async (request, reply) => {
        const { id } = request.body;
        if (!(await pairing.unpair(id))) {
            return reply
                .code(errorStatus['not-found'])
                .send(errorReply('not-found', `no paired device ${id}`));
        }
        // Its token no longer works, and what it has open is closed at once.
        for (const socket of connections.get(id) ?? []) {
            socket.destroy();
        }
        connections.delete(id);
        return {};
    });

    // --- Live traffic ----------------------------------------------------------------------------

    await app.register(fastifyWebsocket, { options: { maxPayload: maxMessageBytes } });
    app.route({
        method: 'GET',
        url: paths.live,
        // A plain request, not a WebSocket handshake: refuse it like any other bad request.
        handler: (_request, reply) =>
            reply
                .code(400)
                .send(
                    errorReply('invalid-request', `${paths.live} takes WebSocket connections only`),
                ),
        wsHandler: (socket, request) => {
            const client: Client = socket;
            const fromDevice = devices.has(request);
            hub.add(client);
            socket.on('close', () => hub.remove(client));
            socket.on('error', () => hub.remove(client));
            socket.on('message', (data, isBinary) => {
                const problem = isBinary ? 'messages must be JSON text' : runCommand(String(data));
                if (problem !== undefined) {
                    send(client, { type: 'error', message: problem });
                }
            });

            /** Carries out one command; returns why it couldn't be, if it couldn't at once. */
            function runCommand(text: string): string | undefined {
                let value: unknown;
                try {
                    value = JSON.parse(text);
                } catch {
                    return 'not JSON';
                }
                if (!commandChecker.Check(value)) {
                    const [first] = commandChecker.Errors(value);
                    return `not a command: ${first ? `${first.instancePath} ${first.message}` : 'invalid'}`;
                }
                switch (value.type) {
                    case 'note.on':
                        return notifyProblem(
                            audio.notify('note.on', { key: value.key, velocity: value.velocity }),
                        );
                    case 'note.off':
                        return notifyProblem(audio.notify('note.off', { key: value.key }));
                    case 'pedal':
                        return notifyProblem(audio.notify('pedal', { down: value.down }));
                    case 'settings.set': {
                        // Refused at once, like every other bad command, so the reply comes before
                        // anything the client sends next is handled.
                        const notHere = fromDevice
                            ? thisComputerSetting(Object.keys(value.values))
                            : undefined;
                        if (notHere !== undefined) {
                            return onlyThisComputer(notHere);
                        }
                        const problem = settings.check(value.values);
                        if (problem !== undefined) {
                            return problem;
                        }
                        // Success reaches every client as a `settings` event, from the audio service.
                        settings.change(value.values).catch((error: unknown) => {
                            const message = error instanceof Error ? error.message : String(error);
                            send(client, { type: 'error', message });
                        });
                        return undefined;
                    }
                }
            }
        },
    });

    return app;
}
