// The screen a device on the network sees until it has paired: the code shown on the computer
// piano-lab runs on, and a name for this device. Scanning the QR code beside the code opens this
// screen with the code already filled in.

import { Alert, Box, Button, Paper, Stack, TextField, Typography } from '@mui/material';
import { maxDeviceNameLength, pairingCodeDigits } from '@piano-lab/web-api';
import { useState, type FormEvent, type ReactNode } from 'react';
import { useApi, useSender } from '../piano.tsx';
import { guessDeviceName } from './deviceName.ts';

/** The fragment a pairing QR code adds to piano-lab's address: `#pair=12345678`. */
const pairFragment = new RegExp(`^#pair=([0-9]{${pairingCodeDigits}})$`);

/**
 * The pairing code in the page's address (from a QR code), if there is one. It's taken out of the
 * address at once, so it isn't left in the browser's history or a bookmark.
 */
export function takePairCode(location: Location, history: History): string | undefined {
    if (location.hash === '') return undefined;
    const code = pairFragment.exec(location.hash)?.[1];
    history.replaceState(history.state, '', `${location.pathname}${location.search}`);
    return code;
}

interface Props {
    /** A code from the page's address, to fill in. */
    code?: string | undefined;
    /** Called once this device has paired, before the link opens. */
    onPaired?: () => void;
}

export function PairingScreen({ code: given = '', onPaired }: Props): ReactNode {
    const api = useApi();
    const sender = useSender();
    const [code, setCode] = useState(given);
    const [name, setName] = useState(() => guessDeviceName(navigator.userAgent));
    const [problem, setProblem] = useState<string>();
    const [busy, setBusy] = useState(false);
    const codeComplete = new RegExp(`^[0-9]{${pairingCodeDigits}}$`).test(code);
    const nameOk = name.trim() !== '';

    const submit = async (event: FormEvent) => {
        event.preventDefault();
        setBusy(true);
        setProblem(undefined);
        const result = await api.pair(code, name.trim());
        setBusy(false);
        if (result.ok) {
            // The token came as a cookie: the link opens now, and the piano with it.
            onPaired?.();
            sender.start();
        } else {
            setProblem(result.message);
        }
    };

    return (
        <Box
            component="main"
            sx={{ minHeight: '100dvh', display: 'grid', placeItems: 'center', p: 2 }}
        >
            <Paper variant="outlined" sx={{ p: 3, width: 'min(440px, 100%)' }}>
                <Box component="form" onSubmit={(event) => void submit(event)} noValidate>
                    <Stack spacing={2}>
                        <Typography variant="h5" component="h1">
                            Pair with piano-lab
                        </Typography>
                        <Typography variant="body2" color="text.secondary">
                            On the computer piano-lab runs on, open Settings, then Pair a device,
                            and enter the code it shows.
                        </Typography>
                        <TextField
                            label="Pairing code"
                            value={code}
                            onChange={(event) =>
                                setCode(
                                    event.target.value
                                        .replace(/[^0-9]/g, '')
                                        .slice(0, pairingCodeDigits),
                                )
                            }
                            autoComplete="one-time-code"
                            slotProps={{
                                htmlInput: {
                                    inputMode: 'numeric',
                                    maxLength: pairingCodeDigits,
                                    style: { letterSpacing: '0.3em', fontSize: '1.5rem' },
                                },
                            }}
                        />
                        <TextField
                            label="This device's name"
                            value={name}
                            onChange={(event) => setName(event.target.value)}
                            helperText="How it's listed on the computer piano-lab runs on"
                            slotProps={{ htmlInput: { maxLength: maxDeviceNameLength } }}
                        />
                        {problem !== undefined && <Alert severity="error">{problem}</Alert>}
                        <Button
                            type="submit"
                            variant="contained"
                            size="large"
                            disabled={!codeComplete || !nameOk || busy}
                        >
                            Pair
                        </Button>
                    </Stack>
                </Box>
            </Paper>
        </Box>
    );
}
