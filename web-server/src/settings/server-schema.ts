// The web server's own part of settings.toml, `[server]`: how piano-lab is reached. Declared here
// as data, like the audio service's part (`piano-lab-audio schema`), and read by the same layer.

import { defaultPort } from '@piano-lab/web-api';
import { loadSettings, readPendingSave } from './files.ts';
import type { SettingsSchema } from './schema.ts';

/** `server.listen`'s values: this computer only, or paired devices on the network too. */
export const listenChoices = ['local', 'network'] as const;
export type Listen = (typeof listenChoices)[number];

/** The web server's settings. */
export const serverSchema: SettingsSchema = {
    sections: [
        {
            name: 'server',
            about: 'How piano-lab is reached: from this computer only, or from paired devices on the network too.',
            devices: false,
            notSettable: '',
            notSettableReason: '',
            retired: [],
            retiredReason: '',
        },
    ],
    settings: [
        {
            name: 'server.listen',
            kind: 'text',
            unit: '',
            description:
                'Who can reach piano-lab: "local" is this computer only; "network" adds devices on the network, once paired',
            defaultValue: 'local',
            integer: false,
            restartsDevices: false,
            startupOnly: false,
            choices: [...listenChoices],
        },
        {
            name: 'server.port',
            kind: 'number',
            min: 1,
            max: 65_535,
            unit: '',
            description: 'The port piano-lab listens on; used from the next start',
            defaultValue: defaultPort,
            integer: true,
            restartsDevices: false,
            startupOnly: true,
        },
    ],
    presets: [],
};

/** The sections the web server owns. */
export const serverSections: ReadonlySet<string> = new Set(
    serverSchema.sections.map((section) => section.name),
);

/**
 * The port settings.toml (`file`) says piano-lab listens on, for `piano-lab stop` and `status`:
 * read as piano-lab would at its next start (from a cut-off save's copy, if whole), but quietly.
 * Problems are the running piano-lab's to report; any that stop it being read mean the built-in
 * port, as they would for piano-lab itself.
 */
export async function portInFile(file: string): Promise<number> {
    const loaded =
        (await readPendingSave(file, serverSchema))?.loaded ??
        (await loadSettings(file, serverSchema));
    const port = 'error' in loaded ? undefined : loaded.values.get('server.port');
    return typeof port === 'number' ? port : defaultPort;
}
