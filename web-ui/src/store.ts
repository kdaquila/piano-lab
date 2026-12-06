// What the web UI knows about the piano, in one Zustand store. Kept flat and normalized: every
// collection is keyed by its id (a setting's name, a key's MIDI note number, a log line's number),
// with no nested trees, so each component picks out exactly what it shows.

import type {
    AudioLoad,
    ClientInfo,
    Devices,
    LogLevel,
    NewPairingCode,
    PairedDevice,
    Problem,
    ServiceState,
    SettingInfo,
    SettingsPreset,
    Soundboard,
    SoundboardModes,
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
    /** It says a lasting problem began (see `PianoState.problems`); otherwise it's a one-off. */
    problem: boolean;
    /** Whether it has been shown in the open log panel. */
    seen: boolean;
}

/** A line from piano-lab's log, as it sends it. */
export interface PianoLabLogLine {
    level: LogEntry['level'];
    message: string;
    /** When piano-lab logged it, in milliseconds since 1970 (by piano-lab's clock). */
    at: number;
    problem: boolean;
}

/** The most log lines kept; older ones are dropped. */
export const maxLogEntries = 500;
/** The most recent notes played kept for the touch's graph. */
export const maxPlayedNotes = 64;

/** A note played on the piano (from any source), for the touch's graph. */
export interface PlayedNoteSeen {
    /** Counts up from 1 with each note played, so each has its own. */
    id: number;
    /** MIDI note number. */
    key: number;
    /** 0 to 1: the MIDI velocity over 127. */
    velocity: number;
    /** When this page heard of it, in milliseconds since 1970. */
    at: number;
}

export interface PianoState {
    client: Client;
    connection: Connection;
    /** What the audio service is doing, as piano-lab last said; undefined until it has. */
    service: ServiceState | undefined;
    /** Every setting's current value, by name. */
    settings: Record<string, SettingValue>;
    /** Every setting's description, by name. */
    schema: Record<string, SettingInfo>;
    /** The presets: settings chosen together, e.g. a whole piano's strings. */
    presets: readonly SettingsPreset[];
    /** The audio outputs and MIDI inputs piano-lab can open, once read. */
    devices: Devices | undefined;
    /** The keys held down on the piano (from any source), by MIDI note number. */
    heldKeys: Record<number, true>;
    /** The most recent notes played (from any source), oldest first, at most `maxPlayedNotes`. */
    played: readonly PlayedNoteSeen[];
    /** Whether the sustain pedal is down on the piano (from any source). */
    pedal: boolean;
    /** The output level: the loudest recent sample, 0 to 1 (more when clipping). */
    level: number;
    /**
     * How much of the audio blocks' time the piano took to render over the last second, while
     * the audio service runs; undefined until it says.
     */
    load: AudioLoad | undefined;
    /** piano-lab's lasting problems true now, the most serious first; empty until it says. */
    problems: Problem[];
    /** The soundboard as piano-lab lays it out from the settings; undefined until it says. */
    soundboard: Soundboard | undefined;
    /** The soundboard's modes, solved from it; undefined until piano-lab says. */
    soundboardModes: SoundboardModes | undefined;
    /** The log lines, oldest first, by id. */
    logIds: number[];
    logById: Record<number, LogEntry>;
    nextLogId: number;
    /**
     * When piano-lab logged the newest of its lines seen in the log panel (by its clock), so the
     * lines it sends again on reconnecting stay seen.
     */
    logSeenAt: number;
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
    setPresets(presets: readonly SettingsPreset[]): void;
    setDevices(devices: Devices): void;
    setHeldKeys(keys: readonly number[]): void;
    /** Notes were played, heard of at `at`. */
    addPlayed(notes: readonly { key: number; velocity: number }[], at?: number): void;
    setPedal(down: boolean): void;
    setLevel(peak: number): void;
    setLoad(load: AudioLoad): void;
    setProblems(problems: readonly Problem[]): void;
    setSoundboard(soundboard: Soundboard): void;
    setSoundboardModes(modes: SoundboardModes): void;
    /** A one-off line from this page. */
    addLog(level: LogEntry['level'], message: string, at?: number): void;
    addPianoLabLog(line: PianoLabLogLine): void;
    /** Drops piano-lab's own lines, which it's about to send again; keeps this page's. */
    dropPianoLabLog(): void;
    /** Every line so far has been shown in the open log panel. */
    markLogSeen(): void;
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
    presets: [],
    devices: undefined,
    heldKeys: {},
    played: [],
    pedal: false,
    level: 0,
    load: undefined,
    problems: [],
    soundboard: undefined,
    soundboardModes: undefined,
    logIds: [],
    logById: {},
    nextLogId: 1,
    logSeenAt: 0,
    pairedIds: undefined,
    pairedById: {},
    pairingCode: undefined,
};

/** `state`'s log with `entry` added as the newest line, dropping the oldest beyond the limit. */
function withLogEntry(
    state: PianoState,
    entry: Omit<LogEntry, 'id'>,
): Pick<PianoState, 'logIds' | 'logById' | 'nextLogId'> {
    const id = state.nextLogId;
    const kept = state.logIds.slice(-(maxLogEntries - 1));
    const logById: Record<number, LogEntry> = {};
    for (const old of kept) {
        const line = state.logById[old];
        if (line !== undefined) logById[old] = line;
    }
    logById[id] = { id, ...entry };
    return { logIds: [...kept, id], logById, nextLogId: id + 1 };
}

/** Something wrong, as the status line shows it. */
export type StatusProblem = Pick<LogEntry, 'level' | 'message'>;

/**
 * What the status line shows: the most serious lasting problem true now; failing that, the most
 * serious one-off problem not yet seen in the log panel (the latest, of those as serious);
 * undefined when there's neither.
 */
export function statusProblem(state: PianoState): StatusProblem | undefined {
    const lasting =
        state.problems.find((problem) => problem.level === 'error') ?? state.problems[0];
    if (lasting !== undefined) return lasting;
    let found: LogEntry | undefined;
    for (const id of state.logIds) {
        const entry = state.logById[id];
        if (entry === undefined || entry.level === 'info' || entry.problem || entry.seen) continue;
        if (found === undefined || entry.level === 'error' || found.level === 'warning') {
            found = entry;
        }
    }
    return found;
}

/** Makes a store (the app has one, `usePiano`; tests make their own). */
export function createPianoStore() {
    return create<PianoStore>()((set) => ({
        ...initialState,
        // While the link is down nothing about piano-lab is known for sure: it says again on
        // reconnecting what's held, what the audio service is doing and what's wrong.
        setConnection: (connection) =>
            set(
                connection === 'open'
                    ? { connection }
                    : {
                          connection,
                          heldKeys: {},
                          pedal: false,
                          level: 0,
                          load: undefined,
                          service: undefined,
                          problems: [],
                      },
            ),
        setClient: (client) => set({ client }),
        // The load is only known while the audio service runs; it says again once a second.
        setService: (service) =>
            set(service === 'running' ? { service } : { service, load: undefined }),
        setSettings: (values) => set({ settings: { ...values } }),
        setSchema: (infos) => set({ schema: Object.fromEntries(infos.map((i) => [i.name, i])) }),
        setPresets: (presets) => set({ presets }),
        setDevices: (devices) => set({ devices }),
        setHeldKeys: (keys) =>
            set({ heldKeys: Object.fromEntries(keys.map((key) => [key, true as const])) }),
        addPlayed: (notes, at = Date.now()) =>
            set((state) => ({
                played: [
                    ...state.played,
                    ...notes.map((note, i) => ({
                        id: (state.played.at(-1)?.id ?? 0) + i + 1,
                        key: note.key,
                        velocity: note.velocity,
                        at,
                    })),
                ].slice(-maxPlayedNotes),
            })),
        setPedal: (pedal) => set({ pedal }),
        setLevel: (level) => set({ level }),
        setLoad: (load) => set({ load }),
        setProblems: (problems) => set({ problems: [...problems] }),
        setSoundboard: (soundboard) => set({ soundboard }),
        setSoundboardModes: (soundboardModes) => set({ soundboardModes }),
        addLog: (level, message, at = Date.now()) =>
            set((state) =>
                withLogEntry(state, {
                    source: 'page',
                    at,
                    level,
                    message,
                    problem: false,
                    seen: false,
                }),
            ),
        addPianoLabLog: (line) =>
            set((state) =>
                withLogEntry(state, {
                    source: 'piano-lab',
                    ...line,
                    seen: line.at <= state.logSeenAt,
                }),
            ),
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
        markLogSeen: () =>
            set((state) => {
                const unseen = state.logIds.filter((id) => state.logById[id]?.seen === false);
                if (unseen.length === 0) return state;
                const logById = { ...state.logById };
                let logSeenAt = state.logSeenAt;
                for (const id of unseen) {
                    const entry = logById[id];
                    if (entry === undefined) continue;
                    logById[id] = { ...entry, seen: true };
                    if (entry.source === 'piano-lab') logSeenAt = Math.max(logSeenAt, entry.at);
                }
                return { logById, logSeenAt };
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
