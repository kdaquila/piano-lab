// The settings panel's Network section. On the computer piano-lab runs on: the switch for network
// mode, pairing a device (the address, a code and a QR code of both), and the paired devices,
// each of which can be unpaired. On a paired device: only which device this is, since who gets
// in is decided on the computer.

import {
    Alert,
    Button,
    Dialog,
    DialogActions,
    DialogContent,
    DialogTitle,
    FormControl,
    FormControlLabel,
    InputLabel,
    List,
    ListItem,
    ListItemText,
    MenuItem,
    Select,
    Stack,
    Switch,
    Typography,
} from '@mui/material';
import type { NewPairingCode, PairedDevices } from '@piano-lab/web-api';
import { useEffect, useEffectEvent, useState, type ReactNode } from 'react';
import type { Result } from '../api.ts';
import { useApi, usePiano, usePianoStore, useSender } from '../piano.tsx';
import { QrCode } from './QrCode.tsx';

/** How often the paired devices are read again while they're on screen, in milliseconds. */
export const devicesRefreshMs = 3_000;

/** Touch-sized buttons: 44 px at least (.claude/rules/web-ui.md). */
const touchSize = { minHeight: 44, minWidth: 44 };

export function NetworkSettings(): ReactNode {
    const client = usePiano((state) => state.client);
    if (client === 'unknown' || client === 'unpaired') return null;
    if (!client.thisComputer) {
        return (
            <Stack spacing={1}>
                <Typography variant="subtitle1" component="h3">
                    Network
                </Typography>
                <Typography variant="body2" color="text.secondary">
                    This device is paired as “{client.device.name}”. Network mode and pairing are
                    managed on the computer piano-lab runs on.
                </Typography>
            </Stack>
        );
    }
    return <ThisComputer />;
}

/** The Network section on the computer piano-lab runs on. */
function ThisComputer(): ReactNode {
    const api = useApi();
    const store = usePianoStore();
    const sender = useSender();
    const listen = usePiano((state) => state.settings['server.listen']);
    const loaded = usePiano((state) => state.pairedIds !== undefined);
    const [pairing, setPairing] = useState(false);
    const [problem, setProblem] = useState<string>();

    /** Puts what reading the devices came to in the store. */
    const show = (result: Result<PairedDevices>) => {
        if (result.ok) {
            store.getState().setPairedDevices(result.value);
            setProblem(undefined);
        } else {
            setProblem(result.message);
        }
    };
    const showRead = useEffectEvent(show);

    // Read now, then every few seconds, so a device that pairs shows up.
    useEffect(() => {
        let mounted = true;
        const read = async () => {
            const result = await api.pairedDevices();
            if (mounted) showRead(result);
        };
        void read();
        const timer = setInterval(() => void read(), devicesRefreshMs);
        return () => {
            mounted = false;
            clearInterval(timer);
        };
    }, [api]);

    const unpair = async (id: string) => {
        const result = await api.unpair(id);
        if (!result.ok) setProblem(result.message);
        show(await api.pairedDevices());
    };

    const on = listen === 'network';
    return (
        <Stack spacing={1}>
            <Typography variant="subtitle1" component="h3">
                Network
            </Typography>
            <FormControlLabel
                control={
                    <Switch
                        checked={on}
                        disabled={typeof listen !== 'string'}
                        onChange={(event) =>
                            sender.setSettings({
                                'server.listen': event.target.checked ? 'network' : 'local',
                            })
                        }
                    />
                }
                label="Network mode"
            />
            <Typography variant="body2" color="text.secondary">
                Lets phones and tablets on this computer’s network use piano-lab once they’re
                paired. Nothing it sends is encrypted, so use it on a network you trust.
            </Typography>
            {on && (
                // Once the paired devices are known, so the dialog can tell a new one from them.
                <Button
                    variant="outlined"
                    disabled={!loaded}
                    onClick={() => setPairing(true)}
                    sx={touchSize}
                >
                    Pair a device
                </Button>
            )}
            {problem !== undefined && <Alert severity="warning">{problem}</Alert>}
            <PairedList onUnpair={(id) => void unpair(id)} />
            {pairing && <PairDialog onClose={() => setPairing(false)} />}
        </Stack>
    );
}

/** The paired devices, from the store, each with its Unpair button. */
function PairedList({ onUnpair }: { onUnpair: (id: string) => void }): ReactNode {
    const ids = usePiano((state) => state.pairedIds);
    const byId = usePiano((state) => state.pairedById);
    if (ids === undefined || ids.length === 0) return null;
    return (
        <>
            <Typography variant="subtitle2" component="h4" sx={{ pt: 1 }}>
                Paired devices
            </Typography>
            <List dense disablePadding aria-label="Paired devices">
                {ids.map((id) => {
                    const device = byId[id];
                    if (device === undefined) return null;
                    return (
                        <ListItem
                            key={id}
                            disableGutters
                            sx={{ pr: 12 }}
                            secondaryAction={
                                <Button
                                    color="error"
                                    onClick={() => onUnpair(id)}
                                    aria-label={`Unpair ${device.name}`}
                                    sx={touchSize}
                                >
                                    Unpair
                                </Button>
                            }
                        >
                            <ListItemText
                                primary={device.name}
                                secondary={`Paired ${formatDate(device.pairedAt)} · last seen ${formatAgo(device.lastSeen)}`}
                            />
                        </ListItem>
                    );
                })}
            </List>
        </>
    );
}

/** The pairing dialog: the address, a new code, and a QR code that holds both. */
function PairDialog({ onClose }: { onClose: () => void }): ReactNode {
    const api = useApi();
    const store = usePianoStore();
    const code = usePiano((state) => state.pairingCode);
    const ids = usePiano((state) => state.pairedIds);
    const byId = usePiano((state) => state.pairedById);
    const [problem, setProblem] = useState<string>();
    const [url, setUrl] = useState<string>();
    const [now, setNow] = useState(() => Date.now());
    // The devices paired before the dialog opened (it opens only once they're known), so a new
    // one can be greeted.
    const [before] = useState(() => new Set(ids));
    const newId = ids?.find((id) => !before.has(id));
    const newDevice = newId === undefined ? undefined : byId[newId];

    /** Puts what asking for a code came to in the store. */
    const show = (result: Result<NewPairingCode>) => {
        if (result.ok) {
            store.getState().setPairingCode(result.value);
            setUrl((chosen) => chosen ?? result.value.urls[0]);
            setProblem(undefined);
        } else {
            setProblem(result.message);
        }
    };
    const showAsked = useEffectEvent(show);

    // A code is asked for on opening, and forgotten on closing; "New code" asks for another.
    useEffect(() => {
        let mounted = true;
        void api.newCode().then((result) => {
            if (mounted) showAsked(result);
        });
        return () => {
            mounted = false;
            store.getState().setPairingCode(undefined);
        };
    }, [api, store]);

    useEffect(() => {
        const timer = setInterval(() => setNow(Date.now()), 1_000);
        return () => clearInterval(timer);
    }, []);

    const left = code === undefined ? 0 : Math.max(0, code.expiresAt - now);
    const expired = code !== undefined && left === 0;
    const urls = code === undefined ? [] : code.urls;

    return (
        <Dialog open onClose={onClose} aria-labelledby="pair-title">
            <DialogTitle id="pair-title">Pair a device</DialogTitle>
            <DialogContent>
                <Stack spacing={2} sx={{ alignItems: 'center' }}>
                    {problem !== undefined && <Alert severity="error">{problem}</Alert>}
                    {newDevice !== undefined && (
                        <Alert severity="success">“{newDevice.name}” is paired.</Alert>
                    )}
                    {code !== undefined && urls.length === 0 && (
                        <Alert severity="warning">
                            This computer isn’t on a network right now.
                        </Alert>
                    )}
                    {code !== undefined && url !== undefined && newDevice === undefined && (
                        <>
                            <Typography variant="body2" color="text.secondary">
                                Scan this with the phone or tablet’s camera, or open the address in
                                its browser and enter the code.
                            </Typography>
                            {!expired && (
                                <QrCode
                                    text={`${url}/#pair=${code.code}`}
                                    label="QR code to pair a device"
                                />
                            )}
                            {urls.length > 1 ? (
                                <FormControl fullWidth>
                                    <InputLabel id="pair-address">Address</InputLabel>
                                    <Select
                                        labelId="pair-address"
                                        label="Address"
                                        value={url}
                                        onChange={(event) => setUrl(event.target.value)}
                                    >
                                        {urls.map((each) => (
                                            <MenuItem key={each} value={each}>
                                                {each}
                                            </MenuItem>
                                        ))}
                                    </Select>
                                </FormControl>
                            ) : (
                                <Typography variant="h6" component="p">
                                    {url}
                                </Typography>
                            )}
                            <Typography
                                variant="h3"
                                component="p"
                                aria-label="Pairing code"
                                sx={{ fontFamily: 'monospace', letterSpacing: '0.1em' }}
                            >
                                {expired ? '—' : `${code.code.slice(0, 4)} ${code.code.slice(4)}`}
                            </Typography>
                            <Typography variant="body2" color="text.secondary">
                                {expired
                                    ? 'This code has expired.'
                                    : `Works once, for ${formatLeft(left)}.`}
                            </Typography>
                        </>
                    )}
                </Stack>
            </DialogContent>
            <DialogActions>
                {newDevice === undefined && (
                    <Button onClick={() => void api.newCode().then(show)} sx={touchSize}>
                        New code
                    </Button>
                )}
                <Button onClick={onClose} sx={touchSize}>
                    {newDevice === undefined ? 'Cancel' : 'Done'}
                </Button>
            </DialogActions>
        </Dialog>
    );
}

/** `ms` as minutes and seconds, e.g. "4:05". */
function formatLeft(ms: number): string {
    const seconds = Math.ceil(ms / 1000);
    return `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, '0')}`;
}

/** A date, as people here write it. */
function formatDate(at: number): string {
    return new Date(at).toLocaleDateString(undefined, { dateStyle: 'medium' });
}

/** How long ago `at` was, e.g. "5 minutes ago", or "just now". */
export function formatAgo(at: number, now: number = Date.now()): string {
    const minutes = Math.floor((now - at) / 60_000);
    if (minutes < 1) return 'just now';
    const format = new Intl.RelativeTimeFormat(undefined, { numeric: 'auto' });
    if (minutes < 60) return format.format(-minutes, 'minute');
    const hours = Math.floor(minutes / 60);
    if (hours < 24) return format.format(-hours, 'hour');
    return format.format(-Math.floor(hours / 24), 'day');
}
