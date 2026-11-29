// Pairing in the web UI: the device's pairing screen, the laptop's Network section (the switch,
// the pairing dialog with its code and QR code, and the paired devices), and the helpers behind
// them.

import { act, fireEvent, render, screen, waitFor, within } from '@testing-library/react';
import { describe, expect, it, vi } from 'vitest';
import type { PairedDevice } from '@piano-lab/web-api';
import { App } from '../src/App.tsx';
import { guessDeviceName } from '../src/pairing/deviceName.ts';
import { NetworkSettings, formatAgo } from '../src/pairing/NetworkSettings.tsx';
import { takePairCode } from '../src/pairing/PairingScreen.tsx';
import { qrPath } from '../src/pairing/QrCode.tsx';
import { PianoProvider } from '../src/piano.tsx';
import { createPianoStore, type Client } from '../src/store.ts';
import { standInApi, standInSender } from './stand-ins.ts';

const phone: PairedDevice = { id: 'abc', name: 'Chrome on Android', pairedAt: 1, lastSeen: 1 };

function setUp(
    client: Client,
    ui: 'app' | 'network',
    { pairCode, devices = [] }: { pairCode?: string; devices?: PairedDevice[] } = {},
) {
    const store = createPianoStore();
    store.getState().setClient(client);
    const sender = standInSender();
    const api = standInApi();
    api.pairedDevices.mockResolvedValue({ ok: true, value: devices });
    render(
        <PianoProvider store={store} sender={sender} api={api}>
            {ui === 'app' ? <App pairCode={pairCode} /> : <NetworkSettings />}
        </PianoProvider>,
    );
    return { store, sender, api };
}

describe('the pairing screen', () => {
    it('is shown instead of the piano until the device has paired', () => {
        setUp('unpaired', 'app');
        expect(screen.getByRole('heading', { name: 'Pair with piano-lab' })).toBeDefined();
        expect(screen.queryByRole('button', { name: 'Open settings' })).toBeNull();
    });

    it('fills in the code from a QR code, and pairs with a guessed, editable name', async () => {
        const { api, sender } = setUp('unpaired', 'app', { pairCode: '12345678' });
        const code = screen.getByLabelText<HTMLInputElement>('Pairing code');
        expect(code.value).toBe('12345678');
        const name = screen.getByLabelText<HTMLInputElement>("This device's name");
        expect(name.value).not.toBe('');
        fireEvent.change(name, { target: { value: '  Kitchen tablet ' } });
        api.pair.mockResolvedValueOnce({
            ok: true,
            value: { token: 't', device: { ...phone, name: 'Kitchen tablet' } },
        });
        fireEvent.click(screen.getByRole('button', { name: 'Pair' }));
        await waitFor(() => expect(sender.start).toHaveBeenCalled());
        expect(api.pair).toHaveBeenCalledWith('12345678', 'Kitchen tablet');
    });

    it('takes only digits, and pairs only once all 8 are there', () => {
        setUp('unpaired', 'app');
        const code = screen.getByLabelText<HTMLInputElement>('Pairing code');
        const pair = screen.getByRole('button', { name: 'Pair' });
        fireEvent.change(code, { target: { value: '12a34 567' } });
        expect(code.value).toBe('1234567');
        expect(pair.hasAttribute('disabled')).toBe(true);
        fireEvent.change(code, { target: { value: '123456789' } });
        expect(code.value).toBe('12345678');
        expect(pair.hasAttribute('disabled')).toBe(false);
    });

    it('says why pairing failed', async () => {
        const { api, sender } = setUp('unpaired', 'app', { pairCode: '12345678' });
        api.pair.mockResolvedValueOnce({
            ok: false,
            code: 'wrong-code',
            message: "that code isn't right, or has expired",
        });
        fireEvent.click(screen.getByRole('button', { name: 'Pair' }));
        expect((await screen.findByRole('alert')).textContent).toContain("that code isn't right");
        expect(sender.start).not.toHaveBeenCalled();
    });
});

describe('taking a pairing code from the address', () => {
    function address(hash: string) {
        const location = { hash, pathname: '/', search: '' } as Location;
        const history = {
            state: null,
            replaceState: vi.fn<History['replaceState']>(),
        } as unknown as History;
        return { location, history };
    }

    it('reads #pair=, and clears it from the address', () => {
        const { location, history } = address('#pair=01234567');
        expect(takePairCode(location, history)).toBe('01234567');
        expect(history.replaceState).toHaveBeenCalledWith(null, '', '/');
    });

    it('ignores anything else, and leaves an address without a fragment alone', () => {
        const odd = address('#pair=123');
        expect(takePairCode(odd.location, odd.history)).toBeUndefined();
        const none = address('');
        expect(takePairCode(none.location, none.history)).toBeUndefined();
        expect(none.history.replaceState).not.toHaveBeenCalled();
    });
});

describe('the Network section', () => {
    it('switches network mode, on this computer', () => {
        const { store, sender } = setUp({ thisComputer: true }, 'network');
        act(() => store.getState().setSettings({ 'server.listen': 'local' }));
        expect(screen.queryByRole('button', { name: 'Pair a device' })).toBeNull();
        fireEvent.click(screen.getByRole('switch', { name: 'Network mode' }));
        expect(sender.setSettings).toHaveBeenCalledWith({ 'server.listen': 'network' });
        act(() => store.getState().setSettings({ 'server.listen': 'network' }));
        expect(screen.getByRole('button', { name: 'Pair a device' })).toBeDefined();
    });

    it('shows a code, its QR code and the address, and greets the device that pairs', async () => {
        vi.useFakeTimers({ shouldAdvanceTime: true });
        try {
            const { store, api } = setUp({ thisComputer: true }, 'network');
            act(() => store.getState().setSettings({ 'server.listen': 'network' }));
            api.newCode.mockResolvedValue({
                ok: true,
                value: {
                    code: '12345678',
                    expiresAt: Date.now() + 300_000,
                    urls: ['http://192.168.1.23:4440', 'http://172.20.0.1:4440'],
                },
            });
            const pair = screen.getByRole('button', { name: 'Pair a device' });
            // Not until the paired devices are known.
            expect(pair.hasAttribute('disabled')).toBe(true);
            await waitFor(() => expect(pair.hasAttribute('disabled')).toBe(false));
            fireEvent.click(pair);
            const dialog = await screen.findByRole('dialog');
            expect((await within(dialog).findByLabelText('Pairing code')).textContent).toBe(
                '1234 5678',
            );
            expect(
                within(dialog).getByRole('img', { name: 'QR code to pair a device' }),
            ).toBeDefined();
            // piano-lab's likeliest address comes first.
            expect(within(dialog).getByRole('combobox').textContent).toBe(
                'http://192.168.1.23:4440',
            );
            expect(within(dialog).getByText('Works once, for 5:00.')).toBeDefined();

            api.pairedDevices.mockResolvedValue({ ok: true, value: [phone] });
            await act(() => vi.advanceTimersByTimeAsync(3_000));
            expect(within(dialog).getByText('“Chrome on Android” is paired.')).toBeDefined();
        } finally {
            vi.useRealTimers();
        }
    });

    it('doesn’t greet a device that was paired before the dialog opened', async () => {
        const { store, api } = setUp({ thisComputer: true }, 'network', { devices: [phone] });
        act(() => store.getState().setSettings({ 'server.listen': 'network' }));
        api.newCode.mockResolvedValue({
            ok: true,
            value: { code: '12345678', expiresAt: Date.now() + 300_000, urls: ['http://a:1'] },
        });
        const pair = screen.getByRole('button', { name: 'Pair a device' });
        await waitFor(() => expect(pair.hasAttribute('disabled')).toBe(false));
        fireEvent.click(pair);
        const dialog = await screen.findByRole('dialog');
        expect((await within(dialog).findByLabelText('Pairing code')).textContent).toBe(
            '1234 5678',
        );
        expect(within(dialog).queryByText(/is paired/)).toBeNull();
        // The code is the store's while the dialog shows it.
        expect(store.getState().pairingCode?.code).toBe('12345678');
    });

    it('lists paired devices, and unpairs them', async () => {
        const { api } = setUp({ thisComputer: true }, 'network', { devices: [phone] });
        const unpair = await screen.findByRole('button', { name: 'Unpair Chrome on Android' });
        api.pairedDevices.mockResolvedValue({ ok: true, value: [] });
        fireEvent.click(unpair);
        await waitFor(() => expect(api.unpair).toHaveBeenCalledWith('abc'));
        await waitFor(() =>
            expect(screen.queryByRole('button', { name: 'Unpair Chrome on Android' })).toBeNull(),
        );
    });

    it('on a paired device, only says which device it is', () => {
        const { api } = setUp({ thisComputer: false, device: phone }, 'network');
        expect(screen.queryByRole('switch')).toBeNull();
        expect(screen.getByText(/paired as “Chrome on Android”/)).toBeDefined();
        expect(api.pairedDevices).not.toHaveBeenCalled();
    });
});

describe('the helpers', () => {
    it('guess a device’s name from its browser', () => {
        const cases: [string, string][] = [
            [
                'Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Mobile Safari/537.36',
                'Chrome on Android',
            ],
            [
                'Mozilla/5.0 (iPhone; CPU iPhone OS 18_1 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.1 Mobile/15E148 Safari/604.1',
                'Safari on iPhone',
            ],
            [
                'Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/131.0 Safari/537.36 Edg/131.0',
                'Edge on Windows',
            ],
            [
                'Mozilla/5.0 (Linux; Android 14; SM-S918B) AppleWebKit/537.36 (KHTML, like Gecko) SamsungBrowser/26.0 Chrome/122.0 Mobile Safari/537.36',
                'Samsung Internet on Android',
            ],
            [
                'Mozilla/5.0 (Macintosh; Intel Mac OS X 14.5; rv:132.0) Gecko/20100101 Firefox/132.0',
                'Firefox on Mac',
            ],
            ['curl/8.9', 'A device'],
        ];
        for (const [userAgent, name] of cases) expect(guessDeviceName(userAgent)).toBe(name);
    });

    it('say how long ago a device was seen', () => {
        const now = 10 * 86_400_000;
        expect(formatAgo(now - 30_000, now)).toBe('just now');
        expect(formatAgo(now - 5 * 60_000, now)).toMatch(/5/);
        expect(formatAgo(now - 3 * 86_400_000, now)).toMatch(/3/);
    });

    it('draw a QR code: square, with a quiet border, the same every time', () => {
        const text = 'http://192.168.1.23:4440/#pair=12345678';
        const first = qrPath(text);
        // Version 3 (29 squares) for this length at level M, plus 2 on each side.
        expect(first.width).toBe(33);
        expect(first.path.startsWith('M2 2h1v1h-1z')).toBe(true);
        expect(qrPath(text)).toEqual(first);
    });
});
