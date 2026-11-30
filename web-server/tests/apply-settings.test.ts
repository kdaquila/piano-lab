// Applying a settings change part by part, all or nothing: network mode first, then the audio
// service, and network mode back as it was if the audio service refuses.

import { describe, expect, it, vi } from 'vitest';
import type { SettingValues } from '@piano-lab/web-api';
import { applyByPart, type ApplyParts } from '../src/apply-settings.ts';
import type { Listen } from '../src/settings/server-schema.ts';

/** Stand-in parts: network mode as `on`, and an audio service that applies or refuses. */
function setUp(audioRefuses = false, networkFails = false) {
    let on = false;
    const order: string[] = [];
    const parts: ApplyParts = {
        audioSections: new Set(['string']),
        audio: {
            request: vi.fn<(method: string, values: unknown) => Promise<SettingValues>>(
                async (_method, values) => {
                    order.push('audio');
                    if (audioRefuses) throw new Error('the audio service refused');
                    return values as SettingValues;
                },
            ) as unknown as ApplyParts['audio']['request'],
        },
        networkOn: () => on,
        switchNetwork: vi.fn<(listen: Listen) => Promise<void>>(async (listen) => {
            order.push(`network ${listen}`);
            if (networkFails && listen === 'network') throw new Error('port in use');
            on = listen === 'network';
        }),
        onServerSettings: vi.fn<(values: SettingValues) => void>(),
    };
    return { parts, order, isOn: () => on };
}

describe('applying a change by part', () => {
    it('switches network mode first, then the audio service, and returns both', async () => {
        const { parts, order, isOn } = setUp();
        const applied = await applyByPart(parts)({
            'string.gain': 0.5,
            'server.listen': 'network',
        });
        expect(order).toEqual(['network network', 'audio']);
        expect(applied).toEqual({ 'string.gain': 0.5, 'server.listen': 'network' });
        expect(isOn()).toBe(true);
        expect(parts.onServerSettings).toHaveBeenCalledWith({ 'server.listen': 'network' });
    });

    it('leaves the audio service alone when network mode can’t switch', async () => {
        const { parts, order } = setUp(false, true);
        await expect(
            applyByPart(parts)({ 'string.gain': 0.5, 'server.listen': 'network' }),
        ).rejects.toThrow('port in use');
        expect(order).toEqual(['network network']);
        expect(parts.onServerSettings).not.toHaveBeenCalled();
    });

    it('switches network mode back when the audio service refuses its part', async () => {
        const { parts, order, isOn } = setUp(true);
        await expect(
            applyByPart(parts)({ 'string.gain': 0.5, 'server.listen': 'network' }),
        ).rejects.toThrow('the audio service refused');
        expect(order).toEqual(['network network', 'audio', 'network local']);
        expect(isOn()).toBe(false);
        expect(parts.onServerSettings).not.toHaveBeenCalled();
    });

    it('touches only the parts a change names', async () => {
        const { parts, order } = setUp();
        await applyByPart(parts)({ 'string.gain': 0.5 });
        expect(order).toEqual(['audio']);
        await applyByPart(parts)({ 'server.listen': 'local' });
        expect(order).toEqual(['audio', 'network local']);
    });
});
