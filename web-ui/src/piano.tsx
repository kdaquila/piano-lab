// Hands the store, the link and the web API to every component, so tests can give them their own.

import { createContext, useContext, useMemo, type ReactNode } from 'react';
import { useStore } from 'zustand';
import type { Command, SettingValues } from '@piano-lab/web-api';
import type { Api } from './api.ts';
import type { PianoStore, PianoStoreApi } from './store.ts';

/** What components send to piano-lab (`Live` fits). */
export interface Sender {
    send(command: Command): boolean;
    setSettings(values: SettingValues): boolean;
    /** Opens the link again, e.g. once this device has paired. */
    start(): void;
}

/** The web API requests components make (`Api` fits). */
export type PianoApi = Pick<Api, 'pair' | 'newCode' | 'pairedDevices' | 'unpair'>;

interface Piano {
    store: PianoStoreApi;
    sender: Sender;
    api: PianoApi;
}

const PianoContext = createContext<Piano | undefined>(undefined);

/** Gives `children` the store, the link and the web API. */
export function PianoProvider({
    store,
    sender,
    api,
    children,
}: Piano & { children: ReactNode }): ReactNode {
    const piano = useMemo(() => ({ store, sender, api }), [store, sender, api]);
    return <PianoContext value={piano}>{children}</PianoContext>;
}

function usePianoContext(): Piano {
    const piano = useContext(PianoContext);
    if (piano === undefined) throw new Error('usePiano needs a PianoProvider');
    return piano;
}

/** Picks something out of the store, re-rendering when it changes. */
export function usePiano<T>(select: (state: PianoStore) => T): T {
    return useStore(usePianoContext().store, select);
}

/** The store itself, to put what a request came to in it. */
export function usePianoStore(): PianoStoreApi {
    return usePianoContext().store;
}

/** The link, to send commands. */
export function useSender(): Sender {
    return usePianoContext().sender;
}

/** The web API, for requests. */
export function useApi(): PianoApi {
    return usePianoContext().api;
}
