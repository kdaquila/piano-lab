// What the web UI knows about the piano, in one Zustand store. Kept flat and normalized: every
// collection is keyed by its id (a setting's name, a key's MIDI note number, a log line's number),
// with no nested trees, so each component picks out exactly what it shows.

import type {
    ClientInfo,
    Devices,
    LogLevel,
    NewPairingCode,
    PairedDevice,
    ServiceState,
    SettingInfo,
    SettingValue,
    SettingValues,
} from '@piano-lab/web-api';
import { create } from 'zustand';

/**
 * What this page is to piano-lab: not known yet, a device to pair first, this computer, or a
 * paired device.
 */
export type Client = 'unknown' | 'unpaired' | ClientInfo;

/** The link to piano-lab: connecting (or reconnecting), or open. */
export type Connection = 'connecting' | 'open';

/**
 * Where a log line came from: piano-lab's own log, which it sends again to a page that
 * reconnects, or this page alone (a command piano-lab refused, a message it couldn't read).
 */
export type LogSource = 'piano-lab' | 'page';

/** One line of the log panel. */
export interface LogEntry {
    id: number;
    source: LogSource;
    /** When it arrived, in milliseconds since 1970. */
    at: number;
    level: Exclude<LogLevel, 'debug'>;
    message: string;
}

/** The most log lines kept; older ones are dropped. */
export const maxLogEntries = 500;

export interface PianoState {
    client: Client;
    connection: Connection;
    /** What the audio service is doing, as piano-lab last said; undefined until it has. */
    service: ServiceState | undefined;
    /** Every setting's current value, by name. */
    settings: Record<string, SettingValue>;
    /** Every setting's description, by name. */
    schema: Record<string, SettingInfo>;
    /** The audio outputs and MIDI inputs piano-lab can open, once read. */
    devices: Devices | undefined;
    /** The keys held down on the piano (from any source), by MIDI note number. */
    heldKeys: Record<number, true>;
    /** The output level: the loudest recent sample, 0 to 1 (more when clipping). */
    level: number;
    /** The log lines, oldest first, by id. */
    logIds: number[];
    logById: Record<number, LogEntry>;
    nextLogId: number;
    /**
     * The paired devices' ids, in the order they paired; undefined until read (on this computer
     * only, while its settings are open).
     */
    pairedIds: string[] | undefined;
    /** The paired devices, by id. */
    pairedById: Record<string, PairedDevice>;
    /** The pairing code this computer is showing, if any. */
    pairingCode: NewPairingCode | undefined;
}

/** How the store changes: one function per kind of news. */
export interface PianoActions {
    setClient(client: Client): void;
    setConnection(connection: Connection): void;
    setService(service: ServiceState): void;
    setSettings(values: SettingValues): void;
    setSchema(infos: readonly SettingInfo[]): void;
    setDevices(devices: Devices): void;
    setHeldKeys(keys: readonly number[]): void;
    setLevel(peak: number): void;
    addLog(level: LogEntry['level'], message: string, at?: number, source?: LogSource): void;
    /** Drops piano-lab's own lines, which it's about to send again; keeps this page's. */
    dropPianoLabLog(): void;
    clearLog(): void;
    setPairedDevices(devices: readonly PairedDevice[]): void;
    setPairingCode(code: NewPairingCode | undefined): void;
}

export type PianoStore = PianoState & PianoActions;

/** The state before piano-lab has said anything. */
export const initialState: PianoState = {
    client: 'unknown',
    connection: 'connecting',
    service: undefined,
    settings: {},
    schema: {},
    devices: undefined,
    heldKeys: {},
    level: 0,
    logIds: [],
    logById: {},
    nextLogId: 1,
    pairedIds: undefined,
    pairedById: {},
    pairingCode: undefined,
};

/** Makes a store (the app has one, `usePiano`; tests make their own). */
export function createPianoStore() {
    return create<PianoStore>()((set) => ({
        ...initialState,
        // While the link is down nothing about piano-lab is known for sure: it says again on
        // reconnecting what's held and what the audio service is doing.
        setConnection: (connection) =>
            set(
                connection === 'open'
                    ? { connection }
                    : { connection, heldKeys: {}, level: 0, service: undefined },
            ),
        setClient: (client) => set({ client }),
        setService: (service) => set({ service }),
        setSettings: (values) => set({ settings: { ...values } }),
        setSchema: (infos) => set({ schema: Object.fromEntries(infos.map((i) => [i.name, i])) }),
        setDevices: (devices) => set({ devices }),
        setHeldKeys: (keys) =>
            set({ heldKeys: Object.fromEntries(keys.map((key) => [key, true as const])) }),
        setLevel: (level) => set({ level }),
        addLog: (level, message, at = Date.now(), source = 'page') =>
            set((state) => {
                const id = state.nextLogId;
                const kept = state.logIds.slice(-(maxLogEntries - 1));
                const logById: Record<number, LogEntry> = {};
                for (const old of kept) {
                    const entry = state.logById[old];
                    if (entry !== undefined) logById[old] = entry;
                }
                logById[id] = { id, source, at, level, message };
                return { logIds: [...kept, id], logById, nextLogId: id + 1 };
            }),
        dropPianoLabLog: () =>
            set((state) => {
                const logIds = state.logIds.filter((id) => state.logById[id]?.source === 'page');
                const logById: Record<number, LogEntry> = {};
                for (const id of logIds) {
                    const entry = state.logById[id];
                    if (entry !== undefined) logById[id] = entry;
                }
                return { logIds, logById };
            }),
        clearLog: () => set({ logIds: [], logById: {} }),
        setPairedDevices: (devices) =>
            set({
                pairedIds: devices.map((device) => device.id),
                pairedById: Object.fromEntries(devices.map((device) => [device.id, device])),
            }),
        setPairingCode: (pairingCode) => set({ pairingCode }),
    }));
}

export type PianoStoreApi = ReturnType<typeof createPianoStore>;
