// Network mode's listener. piano-lab always listens on localhost; with `[server] listen =
// "network"` it also listens on every address, so devices on the network can reach it (and pair,
// before anything else answers them: see server.ts). It's switched live: opening adds the
// listener, and closing it ends every connection that came through it, WebSockets included.
//
// The listener is a second HTTP server handing its requests to the same Fastify app, as Fastify
// itself does when it listens on several addresses: `app.routing` for requests, and WebSocket
// upgrades passed to the app's own server, where @fastify/websocket takes them.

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
