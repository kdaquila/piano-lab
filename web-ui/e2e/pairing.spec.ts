// Pairing end to end, in Edge, against a real piano-lab (serve.ts): the laptop's page turns
// network mode on and shows a code; a "phone" (a second, phone-sized browser with its own
// cookies) opens the QR code's address, at this computer's network address, and pairs; the
// laptop sees it in its list and unpairs it, and the phone is back at the pairing screen.

import { devices, expect, test, type APIRequestContext } from '@playwright/test';
import { endToEndPort } from './serve-port.ts';

const api = `http://localhost:${endToEndPort}/api/v0`;

/** A setting's value, as piano-lab has it. */
async function settingValue(request: APIRequestContext, name: string): Promise<number> {
    const values = (await (await request.get(`${api}/settings`)).json()) as Record<string, number>;
    return values[name] ?? Number.NaN;
}

test.beforeEach(async ({ request }) => {
    // Quiet, so the test doesn't startle anyone.
    await request.post(`${api}/settings`, { data: { 'string.gain': 0.03 } });
});

test.afterEach(async ({ request }) => {
    // Network mode off again, for the other tests and the developer's firewall.
    await request.post(`${api}/settings`, { data: { 'server.listen': 'local' } });
});

test('a phone pairs by the QR code, plays, and is unpaired from the laptop', async ({
    page,
    browser,
    request,
}) => {
    const problems: string[] = [];
    page.on('pageerror', (error) => problems.push(error.message));
    await page.goto('/');
    await expect(page.getByRole('status')).toHaveText('Ready', { timeout: 30_000 });

    // On the laptop: network mode on, then a code.
    await page.getByRole('button', { name: 'Open settings' }).click();
    const settings = page.getByRole('region', { name: 'Settings' });
    // The switch follows piano-lab's setting, so it turns on once piano-lab has.
    const networkMode = settings.getByRole('switch', { name: 'Network mode' });
    await networkMode.click();
    await expect(networkMode).toBeChecked();
    await expect(page.getByText('Network on')).toBeVisible();
    await settings.getByRole('button', { name: 'Pair a device' }).click();
    const dialog = page.getByRole('dialog', { name: 'Pair a device' });
    await expect(dialog.getByLabel('Pairing code')).toHaveText(/^\d{4} \d{4}$/);
    test.skip(
        (await dialog.getByText('This computer isn’t on a network right now.').count()) > 0,
        'this computer has no network address',
    );
    await expect(dialog.getByRole('img', { name: 'QR code to pair a device' })).toBeVisible();
    const code = (await dialog.getByLabel('Pairing code').textContent())?.replace(' ', '') ?? '';
    const address =
        (await dialog.getByRole('combobox').count()) > 0
            ? ((await dialog.getByRole('combobox').textContent()) ?? '')
            : ((await dialog.getByText(/^http:\/\//).textContent()) ?? '');
    expect(address).toMatch(/^http:\/\/[\d.]+:\d+$/);

    // On the phone: what the QR code opens.
    const phone = await browser.newContext(devices['Pixel 7']);
    const phonePage = await phone.newPage();
    phonePage.on('pageerror', (error) => problems.push(error.message));
    await phonePage.goto(`${address}/#pair=${code}`);
    await expect(phonePage.getByRole('heading', { name: 'Pair with piano-lab' })).toBeVisible();
    // The code is filled in, and taken out of the address.
    await expect(phonePage.getByLabel('Pairing code')).toHaveValue(code);
    expect(new URL(phonePage.url()).hash).toBe('');
    await expect(phonePage.getByLabel("This device's name")).toHaveValue('Chrome on Android');
    await phonePage.getByLabel("This device's name").fill('Test phone');
    await phonePage.getByRole('button', { name: 'Pair' }).click();
    await expect(phonePage.getByRole('status')).toHaveText('Ready', { timeout: 30_000 });
    // The token is a cookie the page's scripts can't read.
    const [cookie] = await phone.cookies();
    expect(cookie).toMatchObject({ name: 'piano-lab-token', httpOnly: true, sameSite: 'Strict' });

    // The phone is a full remote: it changes the volume...
    const before = await settingValue(request, 'string.gain');
    const volume = phonePage.getByRole('slider', { name: 'Volume' });
    await volume.focus();
    await phonePage.keyboard.press('PageUp');
    await expect.poll(() => settingValue(request, 'string.gain')).toBeGreaterThan(before);
    // ...but can't decide who gets in.
    await phonePage.getByRole('button', { name: 'Open settings' }).click();
    await expect(phonePage.getByText(/paired as “Test phone”/)).toBeVisible();
    await expect(phonePage.getByRole('switch', { name: 'Network mode' })).toHaveCount(0);
    await phonePage.getByRole('button', { name: 'Close settings' }).click();

    // Back on the laptop: it's paired, and listed.
    await expect(dialog.getByText('“Test phone” is paired.')).toBeVisible();
    await dialog.getByRole('button', { name: 'Done' }).click();
    await settings.getByRole('button', { name: 'Unpair Test phone' }).click();
    await expect(settings.getByRole('button', { name: 'Unpair Test phone' })).toHaveCount(0);

    // Its connection was closed, and it's asked to pair again.
    await expect(phonePage.getByRole('heading', { name: 'Pair with piano-lab' })).toBeVisible({
        timeout: 10_000,
    });
    // The used code isn't offered again.
    await expect(phonePage.getByLabel('Pairing code')).toHaveValue('');
    await phone.close();
    expect(problems).toEqual([]);
});
