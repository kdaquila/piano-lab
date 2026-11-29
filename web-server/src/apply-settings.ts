// Applying a settings change: each part applies its own settings, the audio service its sections
// and the web server `[server]` (network mode). A change is all or nothing, so network mode
// switches first: a failure there refuses the change before the audio service is touched, and it
// switches back if the audio service then refuses its part.

import type { SettingValues } from '@piano-lab/web-api';
import type { Audio } from './server.ts';
import { valuesIn } from './settings/schema.ts';
import { serverSections, type Listen } from './settings/server-schema.ts';

/** What applying a change needs. */
export interface ApplyParts {
    /** The audio service's sections. */
    audioSections: ReadonlySet<string>;
    audio: Pick<Audio, 'request'>;
    /** Whether network mode is on now. */
    networkOn: () => boolean;
    /** Turns network mode on or off; rejects, saying why, if it can't. */
    switchNetwork: (listen: Listen) => Promise<void>;
    /** Called with the web server's own settings once a change to them has been applied. */
    onServerSettings: (values: SettingValues) => void;
}

/** Makes the settings layer's `apply`: see the file's comment. */
export function applyByPart(parts: ApplyParts): (changes: SettingValues) => Promise<SettingValues> {
    return async (changes) => {
        const forAudio = valuesIn(changes, parts.audioSections);
        const forServer = valuesIn(changes, serverSections);
        const listen = forServer['server.listen'] as Listen | undefined;
        const before: Listen = parts.networkOn() ? 'network' : 'local';
        if (listen !== undefined) {
            await parts.switchNetwork(listen);
        }
        let applied: SettingValues = {};
        try {
            if (Object.keys(forAudio).length > 0) {
                applied = await parts.audio.request('settings.set', forAudio);
            }
        } catch (error) {
            if (listen !== undefined && listen !== before) {
                await parts.switchNetwork(before).catch(() => {});
            }
            throw error;
        }
        if (listen !== undefined) {
            parts.onServerSettings(forServer);
        }
        return { ...applied, ...forServer };
    };
}
