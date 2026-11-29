// The web UI's HTTP requests to piano-lab beyond what the live link reads: who this page is, and
// pairing. Every reply is checked against the web API's own schemas before it's used.

import {
    ClientInfo,
    ErrorReply,
    NewPairingCode,
    Paired,
    PairedDevices,
    paths,
    type ErrorCode,
} from '@piano-lab/web-api';
import { Type, type TSchema } from 'typebox';
import { Value } from 'typebox/value';

/** What a request came to: its checked reply, or why not. */
export type Result<T> =
    | { ok: true; value: T }
    /** `code` is the web API's, when piano-lab answered with one. */
    | { ok: false; code?: ErrorCode; message: string };

/** What this page is to piano-lab: this computer, a paired device, or a device to pair first. */
export type ClientResult = ClientInfo | 'unpaired';

const Empty = Type.Object({});

/** piano-lab's web API, at `origin`. */
export class Api {
    readonly #origin: string;
    readonly #fetch: typeof fetch;

    /** `fetch` is the browser's by default (tests pass a stand-in). */
    constructor(origin: string, fetchFunction?: typeof fetch) {
        this.#origin = origin;
        this.#fetch = fetchFunction ?? ((...args) => fetch(...args));
    }

    /** Who this page is; undefined when piano-lab can't be reached. */
    async client(): Promise<ClientResult | undefined> {
        const result = await this.request('GET', paths.client, ClientInfo);
        if (result.ok) return result.value;
        return result.code === 'not-paired' ? 'unpaired' : undefined;
    }

    /** Pairs this device with `code`, as `name`. */
    pair(code: string, name: string): Promise<Result<Paired>> {
        return this.request('POST', paths.pair, Paired, { code, name });
    }

    /** A new pairing code (this computer only). */
    newCode(): Promise<Result<NewPairingCode>> {
        return this.request('POST', paths.pairingCode, NewPairingCode);
    }

    /** The paired devices (this computer only). */
    pairedDevices(): Promise<Result<PairedDevices>> {
        return this.request('GET', paths.pairedDevices, PairedDevices);
    }

    /** Unpairs device `id` (this computer only). */
    unpair(id: string): Promise<Result<unknown>> {
        return this.request('POST', paths.unpair, Empty, { id });
    }

    /** Sends a request, and checks its reply against `schema`. */
    async request<S extends TSchema>(
        method: 'GET' | 'POST',
        path: string,
        schema: S,
        body?: object,
    ): Promise<Result<Type.Static<S>>> {
        let response: Response;
        let reply: unknown;
        try {
            response = await this.#fetch(`${this.#origin}${path}`, {
                method,
                ...(body === undefined
                    ? {}
                    : {
                          body: JSON.stringify(body),
                          headers: { 'content-type': 'application/json' },
                      }),
            });
            reply = await response.json();
        } catch {
            return { ok: false, message: "couldn't reach piano-lab" };
        }
        if (response.ok && Value.Check(schema, reply)) {
            return { ok: true, value: reply as Type.Static<S> };
        }
        if (Value.Check(ErrorReply, reply)) {
            return { ok: false, code: reply.error.code, message: reply.error.message };
        }
        return { ok: false, message: `piano-lab answered ${path} unexpectedly` };
    }
}
