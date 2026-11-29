// Network mode: the listener on every address, switched live, and what it lets devices on the
// network reach before they pair (only the web UI's files). Requests "from the network" are sent
// to this computer's own network address, so they arrive from it rather than from loopback.

import { mkdtempSync, rmSync, writeFileSync } from 'node:fs';
import { Agent, createServer, request as httpRequest, type Server } from 'node:http';
import type { AddressInfo, Socket } from 'node:net';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import type { FastifyInstance } from 'fastify';
import { afterAll, afterEach, beforeAll, describe, expect, it } from 'vitest';
import { WebSocket } from 'ws';
import { LiveHub } from '../src/live.ts';
import { isLoopback, NetworkListener, ownAddresses } from '../src/network.ts';
import {
    allowedHost,
    allowedOrigin,
    buildServer,
    type Audio,
    type Settings,
} from '../src/server.ts';

describe('isLoopback', () => {
    it('knows the loopback addresses, in IPv4, IPv6 and IPv4-in-IPv6', () => {
        for (const address of ['127.0.0.1', '127.8.9.10', '::1', '::ffff:127.0.0.1']) {
            expect(isLoopback(address), address).toBe(true);
        }
        for (const address of ['192.168.1.23', '::ffff:192.168.1.23', 'fe80::1', '::', '0.0.0.0']) {
            expect(isLoopback(address), address).toBe(false);
        }
    });
});

describe('the browser protections in network mode', () => {
    const own = new Set(['192.168.1.23', '[fe80::1]']);

    it("allow this computer's own addresses in Host, but never a name", () => {
        expect(allowedHost('192.168.1.23:4440')).toBe(false);
        expect(allowedHost('192.168.1.23:4440', own)).toBe(true);
        expect(allowedHost('[fe80::1]:4440', own)).toBe(true);
        expect(allowedHost('[FE80::0001]:4440', own)).toBe(true);
        expect(allowedHost('localhost:4440', own)).toBe(true);
        expect(allowedHost('192.168.1.24:4440', own)).toBe(false);
        expect(allowedHost('piano.example:4440', own)).toBe(false);
        expect(allowedHost('192.168.1.23.nip.io:4440', own)).toBe(false);
    });

    it("allow piano-lab's own pages at those addresses as the Origin", () => {
        expect(allowedOrigin('http://192.168.1.23:4440', 4440)).toBe(false);
        expect(allowedOrigin('http://192.168.1.23:4440', 4440, own)).toBe(true);
        expect(allowedOrigin('http://[fe80::1]:4440', 4440, own)).toBe(true);
        expect(allowedOrigin('http://192.168.1.23:4441', 4440, own)).toBe(false);
        expect(allowedOrigin('http://192.168.1.24:4440', 4440, own)).toBe(false);
        expect(allowedOrigin('https://192.168.1.23:4440', 4440, own)).toBe(false);
    });
});

/** This computer's first IPv4 address on a network, if it has one. */
const lanAddress = [...ownAddresses()].find((address) => !address.startsWith('['));

describe.skipIf(lanAddress === undefined)('the network listener', () => {
    const address = lanAddress ?? '';
    const log = { info: () => {}, warn: () => {}, error: () => {} };
    const audio: Audio = {
        state: 'stopped',
        request: () => Promise.reject(new Error('not running')),
        notify: () => 'unavailable',
    };
    const settings: Settings = {
        schema: [],
        values: () => ({}),
        check: () => undefined,
        change: () => Promise.resolve({}),
    };
    const webUi = mkdtempSync(join(tmpdir(), 'piano-lab-web-ui-'));
    writeFileSync(join(webUi, 'index.html'), '<!doctype html><title>piano-lab</title>');
    let app: FastifyInstance;
    let network: NetworkListener;
    let port = 0;

    beforeAll(async () => {
        app = await buildServer({
            audio,
            settings,
            hub: new LiveHub(),
            log,
            version: '9.9.9',
            onStop: () => {},
            webUi: { folder: webUi },
            ownAddresses: () => (network.listening ? ownAddresses() : new Set()),
        });
        await app.listen({ host: '127.0.0.1', port: 0 });
        port = (app.server.address() as AddressInfo).port;
        network = new NetworkListener(app, port);
    });

    afterEach(() => network.set('local'));

    afterAll(async () => {
        await app.close();
        rmSync(webUi, { recursive: true, force: true });
    });

    /** A GET of `path` sent to `host` (this computer's network address, or loopback), and its reply. */
    function get(
        host: string,
        path: string,
        agent?: Agent,
    ): Promise<{ status: number; headers: Record<string, unknown>; text: string }> {
        return new Promise((resolve, reject) => {
            const request = httpRequest(
                { host, port, path, agent, headers: { host: `${address}:${port}` } },
                (response) => {
                    let text = '';
                    response.setEncoding('utf8').on('data', (chunk: string) => (text += chunk));
                    response.on('end', () =>
                        resolve({
                            status: response.statusCode ?? 0,
                            headers: response.headers,
                            text,
                        }),
                    );
                },
            );
            request.on('error', reject);
            request.end();
        });
    }

    it("isn't there until network mode is on", async () => {
        expect(network.listening).toBe(false);
        await expect(get(address, '/')).rejects.toMatchObject({ code: 'ECONNREFUSED' });
        // ...and this computer's own address isn't a Host piano-lab answers to.
        expect((await get('127.0.0.1', '/api/v0/status')).status).toBe(403);
    });

    it("answers devices on the network with the web UI's files only, until they pair", async () => {
        await network.set('network');
        expect(network.listening).toBe(true);
        const page = await get(address, '/');
        expect(page.status).toBe(200);
        expect(page.text).toContain('<title>piano-lab</title>');

        for (const path of ['/api/v0/status', '/api/v0/settings', '/%61pi/v0/status']) {
            const refused = await get(address, path);
            expect(refused.status, path).toBe(401);
            expect(refused.headers['www-authenticate']).toBe('Bearer');
            expect(JSON.parse(refused.text)).toEqual({
                error: { code: 'not-paired', message: 'pair this device with piano-lab first' },
            });
        }

        const socket = new WebSocket(`ws://${address}:${port}/api/v0/live`);
        const refusal = await new Promise<string>((resolve) =>
            socket.on('error', (error) => resolve(error.message)),
        );
        expect(refusal).toBe('Unexpected server response: 401');

        // This computer is still trusted, and may now name its own address.
        expect((await get('127.0.0.1', '/api/v0/status')).status).toBe(200);
    });

    it('closes every connection through it when network mode goes off', async () => {
        await network.set('network');
        const agent = new Agent({ keepAlive: true });
        expect((await get(address, '/', agent)).status).toBe(200);
        const [open] = Object.values(agent.freeSockets).flat() as Socket[];
        expect(open).toBeDefined();
        const closed = new Promise<void>((resolve) => open?.once('close', () => resolve()));

        await network.set('local');
        await closed;
        expect(network.listening).toBe(false);
        await expect(get(address, '/')).rejects.toMatchObject({ code: 'ECONNREFUSED' });
        agent.destroy();
    });

    it("says why it couldn't listen, and stays off", async () => {
        // Another program has the port on every address.
        const squatter: Server = createServer();
        await new Promise<void>((resolve) => squatter.listen({ host: '::', port }, resolve));
        try {
            await expect(network.set('network')).rejects.toMatchObject({ code: 'EADDRINUSE' });
            expect(network.listening).toBe(false);
        } finally {
            await new Promise((resolve) => squatter.close(resolve));
        }
        // It can be tried again once the port is free.
        await network.set('network');
        expect(network.listening).toBe(true);
    });
});
