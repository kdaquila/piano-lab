// Pairing through the web API: codes for this computer, pairing from the network, tokens as a
// cookie or a Bearer header, what a paired device may and may not do, and unpairing. Requests
// "from the network" are injected with a network address, so these run on any computer.

import type { FastifyInstance, LightMyRequestResponse } from 'fastify';
import { afterAll, beforeAll, describe, expect, it } from 'vitest';
import {
    paths,
    type ClientInfo,
    type ErrorReply,
    type NewPairingCode,
    type Paired,
    type PairedDevice,
    type SettingValues,
} from '@piano-lab/web-api';
import { LiveHub } from '../src/live.ts';
import { Pairing } from '../src/pairing.ts';
import { buildServer, type Audio, type Settings } from '../src/server.ts';

/** This computer's address on the network, in these tests. */
const ours = '192.168.1.23';
/** A device on the network. */
const phone = '192.168.1.50';
const log = { info: () => {}, warn: () => {}, error: () => {} };
const audio: Audio = {
    state: 'stopped',
    request: () => Promise.reject(new Error('not running')),
    notify: () => 'unavailable',
};
/** The settings changes that reached the settings layer. */
const changes: SettingValues[] = [];
const settings: Settings = {
    schema: [],
    presets: [],
    values: () => ({}),
    check: () => undefined,
    change: (values) => {
        changes.push(values);
        return Promise.resolve(values);
    },
};
let networkOn = true;
/** Whether this computer is on a network (it has an address). */
let onNetwork = true;
let app: FastifyInstance;

beforeAll(async () => {
    app = await buildServer({
        audio,
        settings,
        hub: new LiveHub(),
        pairing: await Pairing.open({ log }),
        log,
        version: '9.9.9',
        onStop: () => {},
        webUi: { problem: 'not built in this test' },
        ownAddresses: () => new Set(networkOn && onNetwork ? [ours] : []),
        networkOn: () => networkOn,
    });
});

afterAll(() => app.close());

/** A request from this computer. */
function local(
    method: 'GET' | 'POST',
    url: string,
    payload?: object,
): Promise<LightMyRequestResponse> {
    return app.inject({
        method,
        url,
        ...(payload === undefined ? {} : { payload }),
        headers: { host: 'localhost:4440' },
    });
}

/** A request from the phone, with these headers. */
function fromPhone(
    method: 'GET' | 'POST',
    url: string,
    {
        payload,
        headers = {},
    }: { payload?: object | undefined; headers?: Record<string, string> } = {},
): Promise<LightMyRequestResponse> {
    return app.inject({
        method,
        url,
        ...(payload === undefined ? {} : { payload }),
        remoteAddress: phone,
        headers: { host: `${ours}:4440`, ...headers },
    });
}

/** A new code, from this computer. */
async function newCode(): Promise<string> {
    return (await local('POST', paths.pairingCode)).json<NewPairingCode>().code;
}

/** Pairs the phone, and returns its token. */
async function pairPhone(name = 'Chrome on Android'): Promise<string> {
    const reply = await fromPhone('POST', paths.pair, { payload: { code: await newCode(), name } });
    expect(reply.statusCode).toBe(200);
    return reply.json<Paired>().token;
}

describe('pairing codes', () => {
    it('are given to this computer, with where devices reach it', async () => {
        const reply = await local('POST', paths.pairingCode);
        expect(reply.statusCode).toBe(200);
        const code = reply.json<NewPairingCode>();
        expect(code.code).toMatch(/^[0-9]{8}$/);
        expect(code.urls).toHaveLength(1);
        expect(code.urls[0]).toMatch(/^http:\/\/192\.168\.1\.23:\d+$/);
    });

    it('are refused while network mode is off', async () => {
        networkOn = false;
        try {
            const reply = await local('POST', paths.pairingCode);
            expect(reply.statusCode).toBe(422);
            expect(reply.json<ErrorReply>().error.code).toBe('refused');
        } finally {
            networkOn = true;
        }
    });

    it('are given with no address while this computer is on no network', async () => {
        onNetwork = false;
        try {
            const reply = await local('POST', paths.pairingCode);
            expect(reply.statusCode).toBe(200);
            expect(reply.json<NewPairingCode>().urls).toEqual([]);
        } finally {
            onNetwork = true;
        }
    });

    it('pair a device once, giving it its token as a cookie too', async () => {
        const code = await newCode();
        const reply = await fromPhone('POST', paths.pair, {
            payload: { code, name: ' Chrome on Android ' },
        });
        expect(reply.statusCode).toBe(200);
        const paired = reply.json<Paired>();
        expect(paired.device.name).toBe('Chrome on Android');
        expect(reply.headers['set-cookie']).toBe(
            `piano-lab-token=${paired.token}; Path=/; HttpOnly; SameSite=Strict; Max-Age=34560000`,
        );

        const again = await fromPhone('POST', paths.pair, { payload: { code, name: 'again' } });
        expect(again.statusCode).toBe(403);
        expect(again.json<ErrorReply>().error.code).toBe('wrong-code');
    });

    it('lock pairing after 10 wrong ones, until a new code is shown', async () => {
        const code = await newCode();
        const wrong = code === '00000000' ? '00000001' : '00000000';
        for (let i = 0; i < 10; i++) {
            const reply = await fromPhone('POST', paths.pair, {
                payload: { code: wrong, name: 'guess' },
            });
            expect(reply.json<ErrorReply>().error.code).toBe('wrong-code');
        }
        const locked = await fromPhone('POST', paths.pair, { payload: { code, name: 'phone' } });
        expect(locked.statusCode).toBe(403);
        expect(locked.json<ErrorReply>().error.code).toBe('pairing-locked');
        await pairPhone();
    });

    it('come with a name: not only spaces, and no control characters', async () => {
        const code = await newCode();
        for (const name of ['   ', '', 'a\nb', 'tab\there', 'x'.repeat(65)]) {
            const reply = await fromPhone('POST', paths.pair, { payload: { code, name } });
            expect(reply.statusCode, JSON.stringify(name)).toBe(400);
        }
    });
});

describe('tokens', () => {
    it('are taken as the cookie or a Bearer header, on every request', async () => {
        const token = await pairPhone();
        const byCookie = await fromPhone('GET', paths.status, {
            headers: { cookie: `other=1; piano-lab-token=${token}` },
        });
        expect(byCookie.statusCode).toBe(200);
        const byBearer = await fromPhone('GET', paths.status, {
            headers: { authorization: `Bearer ${token}` },
        });
        expect(byBearer.statusCode).toBe(200);

        for (const headers of [
            {},
            { cookie: 'piano-lab-token=AAAA' },
            { authorization: 'Bearer AAAA' },
            { authorization: `Basic ${token}` },
            { cookie: `piano-lab-token-x=${token}` },
        ]) {
            const refused = await fromPhone('GET', paths.status, { headers });
            expect(refused.statusCode, JSON.stringify(headers)).toBe(401);
            expect(refused.json<ErrorReply>().error.code).toBe('not-paired');
        }
    });

    it('tell a device who it is, renewing its cookie', async () => {
        const token = await pairPhone('My phone');
        const reply = await fromPhone('GET', paths.client, {
            headers: { cookie: `piano-lab-token=${token}` },
        });
        expect(reply.json<ClientInfo>()).toMatchObject({
            thisComputer: false,
            device: { name: 'My phone' },
        });
        expect(String(reply.headers['set-cookie'])).toContain(`piano-lab-token=${token};`);
        // Scripts sending Bearer get no cookie.
        const script = await fromPhone('GET', paths.client, {
            headers: { authorization: `Bearer ${token}` },
        });
        expect(script.headers['set-cookie']).toBeUndefined();

        expect((await local('GET', paths.client)).json<ClientInfo>()).toEqual({
            thisComputer: true,
        });
    });

    it("don't let a device decide who gets in, but do let it do everything else", async () => {
        const headers = { authorization: `Bearer ${await pairPhone()}` };
        for (const [method, path, payload] of [
            ['POST', paths.pairingCode, undefined],
            ['GET', paths.pairedDevices, undefined],
            ['POST', paths.unpair, { id: 'abc' }],
        ] as const) {
            const reply = await fromPhone(method, path, { payload, headers });
            expect(reply.statusCode, path).toBe(403);
            expect(reply.json<ErrorReply>().error.code).toBe('forbidden');
        }

        changes.length = 0;
        const listen = await fromPhone('POST', paths.settings, {
            payload: { 'string.gain': 0.5, 'server.listen': 'local' },
            headers,
        });
        expect(listen.statusCode).toBe(403);
        expect(listen.json<ErrorReply>().error.message).toBe(
            'server.listen can be changed only on the computer piano-lab runs on',
        );
        expect(changes).toEqual([]);

        const gain = await fromPhone('POST', paths.settings, {
            payload: { 'string.gain': 0.5 },
            headers,
        });
        expect(gain.statusCode).toBe(200);
        expect(changes).toEqual([{ 'string.gain': 0.5 }]);
    });

    it('stop working once their device is unpaired, on this computer', async () => {
        const token = await pairPhone('To forget');
        const listed = (await local('GET', paths.pairedDevices)).json<PairedDevice[]>();
        const id = listed.find((device) => device.name === 'To forget')?.id ?? '';
        expect(id).not.toBe('');

        expect((await local('POST', paths.unpair, { id })).statusCode).toBe(200);
        const after = await fromPhone('GET', paths.status, {
            headers: { authorization: `Bearer ${token}` },
        });
        expect(after.statusCode).toBe(401);
        expect((await local('POST', paths.unpair, { id })).statusCode).toBe(404);
        expect(
            (await local('GET', paths.pairedDevices))
                .json<PairedDevice[]>()
                .some((device) => device.id === id),
        ).toBe(false);
    });
});
