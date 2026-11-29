// The web UI's entry point: takes a pairing code out of the address (from a QR code), makes the
// store, opens the link to the piano-lab that served this page, and draws the app, light or dark
// as the system is set.

import { CssBaseline, ThemeProvider, createTheme } from '@mui/material';
import { StrictMode } from 'react';
import { createRoot } from 'react-dom/client';
import { Api } from './api.ts';
import { App } from './App.tsx';
import { Live } from './live.ts';
import { takePairCode } from './pairing/PairingScreen.tsx';
import { PianoProvider } from './piano.tsx';
import { createPianoStore } from './store.ts';

const theme = createTheme({ colorSchemes: { light: true, dark: true } });
const pairCode = takePairCode(window.location, window.history);
const store = createPianoStore();
const api = new Api(window.location.origin);
const live = new Live({ store, origin: window.location.origin });
live.start();

const root = document.getElementById('root');
if (root === null) throw new Error('the page has no #root');
createRoot(root).render(
    <StrictMode>
        <ThemeProvider theme={theme}>
            <CssBaseline />
            <PianoProvider store={store} sender={live} api={api}>
                <App pairCode={pairCode} />
            </PianoProvider>
        </ThemeProvider>
    </StrictMode>,
);
