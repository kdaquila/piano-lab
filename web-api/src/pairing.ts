// Pairing in the web API: how a device on the network gets a token, and how this computer shows
// pairing codes and lists and unpairs devices. See docs/web-api.md and docs/security.md.

import { Type } from 'typebox';

/** How many digits a pairing code has. */
export const pairingCodeDigits = 8;

/** The longest device name, in characters. */
export const maxDeviceNameLength = 64;

/** The name of the cookie that carries a paired browser's token. */
export const tokenCookie = 'piano-lab-token';

/** A pairing code: 8 digits, e.g. "12345678". */
export const PairingCode = Type.String({ pattern: `^[0-9]{${pairingCodeDigits}}$` });

/** A paired device's id: short and random, unrelated to its token. */
export const DeviceId = Type.String({ minLength: 1, maxLength: 32, pattern: '^[A-Za-z0-9_-]+$' });

/**
 * A device's name, for people: e.g. "Chrome on Android", or a script's own. No control characters,
 * and not only spaces (the web server trims it).
 */
export const DeviceName = Type.String({
    minLength: 1,
    maxLength: maxDeviceNameLength,
    pattern: '^[^\\x00-\\x1F\\x7F]+$',
});

/** `POST /api/v0/pairing/code` (this computer only): a new code, replacing any before it. */
export const NewPairingCode = Type.Object({
    /** The code to enter on the device. */
    code: PairingCode,
    /** When it stops working, in milliseconds since 1970, UTC (5 minutes after it was asked for). */
    expiresAt: Type.Number(),
    /** Where devices on the network reach piano-lab, e.g. "http://192.168.1.23:4440". */
    urls: Type.Array(Type.String()),
});
export type NewPairingCode = Type.Static<typeof NewPairingCode>;

/** `POST /api/v0/pairing/pair`'s body: the code shown on this computer, and the device's name. */
export const PairRequest = Type.Object(
    { code: PairingCode, name: DeviceName },
    { additionalProperties: false },
);
export type PairRequest = Type.Static<typeof PairRequest>;

/** A paired device, as this computer lists it. */
export const PairedDevice = Type.Object({
    id: DeviceId,
    name: Type.String(),
    /** When it paired, in milliseconds since 1970, UTC. */
    pairedAt: Type.Number(),
    /** When it last made a request, in milliseconds since 1970, UTC (to the minute). */
    lastSeen: Type.Number(),
});
export type PairedDevice = Type.Static<typeof PairedDevice>;

/** `POST /api/v0/pairing/pair`'s reply: the device's token, and the device as it's listed. */
export const Paired = Type.Object({
    /** The token, for `Authorization: Bearer` (a browser gets it as a cookie too). */
    token: Type.String(),
    device: PairedDevice,
});
export type Paired = Type.Static<typeof Paired>;

/** `GET /api/v0/pairing/devices` (this computer only): every paired device, in pairing order. */
export const PairedDevices = Type.Array(PairedDevice);
export type PairedDevices = Type.Static<typeof PairedDevices>;

/** `POST /api/v0/pairing/unpair`'s body (this computer only): the device to forget. */
export const UnpairRequest = Type.Object({ id: DeviceId }, { additionalProperties: false });
export type UnpairRequest = Type.Static<typeof UnpairRequest>;

/** `GET /api/v0/client`: who's asking, this computer or a paired device. */
export const ClientInfo = Type.Union([
    Type.Object({ thisComputer: Type.Literal(true) }),
    Type.Object({ thisComputer: Type.Literal(false), device: PairedDevice }),
]);
export type ClientInfo = Type.Static<typeof ClientInfo>;
