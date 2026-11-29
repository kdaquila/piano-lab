// Network mode's listener. piano-lab always listens on localhost; with `[server] listen =
// "network"` it also listens on every address, so devices on the network can reach it (and pair,
// before anything else answers them: see server.ts). It's switched live: opening adds the
// listener, and closing it ends every connection that came through it, WebSockets included.
//
// The listener is a second HTTP server handing its requests to the same Fastify app, as Fastify
// itself does when it listens on several addresses: `app.routing` for requests, and WebSocket
// upgrades passed to the app's own server, where @fastify/websocket takes them.

import { createSocket } from 'node:dgram';
import { createServer, type Server } from 'node:http';
import type { Socket } from 'node:net';
import { networkInterfaces } from 'node:os';
import type { FastifyInstance } from 'fastify';
import type { Listen } from './settings/server-schema.ts';

/** Whether `address`, a connection's remote address, is this computer's loopback. */
export function isLoopback(address: string): boolean {
    const v4 = address.startsWith('::ffff:') ? address.slice('::ffff:'.length) : address;
    return v4.startsWith('127.') || address === '::1';
}

/**
 * This computer's own addresses on its networks (not loopback), as a `Host` header names them:
 * e.g. `192.168.1.23`, or `[fe80::1]` for IPv6 (without a zone, which browsers never send).
 */
export function ownAddresses(): Set<string> {
    const found = new Set<string>();
    for (const list of Object.values(networkInterfaces())) {
        for (const info of list ?? []) {
            if (!info.internal) {
                found.add(
                    info.family === 'IPv6' ? `[${info.address.split('%')[0]}]` : info.address,
                );
            }
        }
    }
    return found;
}

/**
 * The first bytes of the hardware addresses virtual network adapters get (VirtualBox, Hyper-V
 * and WSL, Docker, VMware, Parallels): addresses on them are rarely where a phone is.
 */
const virtualAdapters = [
    '0a:00:27',
    '08:00:27',
    '00:15:5d',
    '02:42:',
    '00:50:56',
    '00:0c:29',
    '00:05:69',
    '00:1c:42',
];

/**
 * The address this computer's own traffic to the wider network goes out from: the one on its
 * default route (usually the Wi-Fi or Ethernet a phone is on). Found by "connecting" a UDP socket
 * to an address reserved for documentation, which sends nothing but makes the system choose.
 * Undefined when there's no such route.
 */
export function defaultRouteAddress(): Promise<string | undefined> {
    return new Promise((resolve) => {
        const socket = createSocket('udp4');
        const done = (address: string | undefined) => {
            socket.close();
            resolve(address);
        };
        socket.once('error', () => done(undefined));
        socket.connect(9, '192.0.2.1', () => {
            try {
                done(socket.address().address);
            } catch {
                done(undefined);
            }
        });
    });
}

/**
 * This computer's IPv4 addresses on its networks, likeliest to reach a phone first: the default
 * route's, then others, then those on virtual adapters.
 */
export async function addressesForDevices(): Promise<string[]> {
    const preferred = await defaultRouteAddress();
    const rank = (address: string, mac: string) =>
        address === preferred
            ? 0
            : virtualAdapters.some((prefix) => mac.startsWith(prefix))
              ? 2
              : 1;
    const found: { address: string; rank: number }[] = [];
    for (const list of Object.values(networkInterfaces())) {
        for (const info of list ?? []) {
            if (!info.internal && info.family === 'IPv4') {
                found.push({
                    address: info.address,
                    rank: rank(info.address, info.mac.toLowerCase()),
                });
            }
        }
    }
    return found.toSorted((a, b) => a.rank - b.rank).map((each) => each.address);
}

/** The listener on every address, for network mode. */
export class NetworkListener {
    readonly #app: FastifyInstance;
    readonly #port: number;
    #server: Server | undefined;
    /** Every connection the listener has open, so closing it can end them all. */
    readonly #sockets = new Set<Socket>();
    /** Opening and closing happen one at a time, in the order asked. */
    #queue: Promise<void> = Promise.resolve();

    /** For `app`, on `port`: opened only once `app` listens (on localhost). */
    constructor(app: FastifyInstance, port: number) {
        this.#app = app;
        this.#port = port;
    }

    /** Whether it's listening. */
    get listening(): boolean {
        return this.#server !== undefined;
    }

    /**
     * Listens on every address for `"network"`, or stops for `"local"`. Rejects with why it
     * couldn't listen (e.g. the port is taken on another address), leaving it closed.
     */
    set(listen: Listen): Promise<void> {
        const next = this.#queue.then(() => (listen === 'network' ? this.#open() : this.#close()));
        this.#queue = next.catch(() => {});
        return next;
    }

    async #open(): Promise<void> {
        if (this.#server !== undefined) {
            return;
        }
        const main = this.#app.server;
        const server = createServer(this.#app.routing);
        // The same timeouts as the app's own server.
        server.keepAliveTimeout = main.keepAliveTimeout;
        server.headersTimeout = main.headersTimeout;
        server.requestTimeout = main.requestTimeout;
        server.on('upgrade', (...args) => main.emit('upgrade', ...args));
        server.on('connection', (socket: Socket) => {
            this.#sockets.add(socket);
            socket.once('close', () => this.#sockets.delete(socket));
        });
        await new Promise<void>((resolve, reject) => {
            server.once('error', reject);
            // `::` takes IPv4 too. Loopback still reaches the localhost listener, which is more
            // specific.
            server.listen({ host: '::', port: this.#port }, () => {
                server.off('error', reject);
                resolve();
            });
        });
        this.#server = server;
    }

    async #close(): Promise<void> {
        const server = this.#server;
        if (server === undefined) {
            return;
        }
        this.#server = undefined;
        const closed = new Promise<void>((resolve) => server.close(() => resolve()));
        for (const socket of this.#sockets) {
            socket.destroy();
        }
        this.#sockets.clear();
        await closed;
    }
}
