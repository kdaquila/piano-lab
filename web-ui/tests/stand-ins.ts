// Stand-ins for the link and the web API, for tests that draw components.

import { vi } from 'vitest';
import type { PianoApi, Sender } from '../src/piano.tsx';

/** A link that accepts everything, recording it. */
export function standInSender(sent: unknown[] = []): Sender {
    return {
        send: vi.fn<Sender['send']>((command) => sent.push(command) > 0),
        setSettings: vi.fn<Sender['setSettings']>(() => true),
        start: vi.fn<Sender['start']>(),
    };
}

/** A web API with no devices paired, and nothing else asked of it. */
export function standInApi(): PianoApi & { [K in keyof PianoApi]: ReturnType<typeof vi.fn> } {
    return {
        pair: vi.fn<PianoApi['pair']>(async () => ({ ok: false, message: 'not in this test' })),
        newCode: vi.fn<PianoApi['newCode']>(async () => ({
            ok: false,
            message: 'not in this test',
        })),
        pairedDevices: vi.fn<PianoApi['pairedDevices']>(async () => ({ ok: true, value: [] })),
        unpair: vi.fn<PianoApi['unpair']>(async () => ({ ok: true, value: {} })),
    };
}
