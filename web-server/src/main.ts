// piano-lab's web server, started by `piano-lab start`: reads the settings, listens on localhost,
// runs the audio service with its settings, connects the two, and opens the web UI in the
// browser. Stops on Ctrl+C or `POST /api/v0/stop`: the audio service first, then any settings
// waiting to be saved are saved.

import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { defaultPort, paths } from '@piano-lab/web-api';
import { AudioService, audioServiceCommand, type Command, type Log } from './audio-service.ts';
import { LiveHub } from './live.ts';
import { consoleLog } from './log.ts';
import { buildServer } from './server.ts';
import { settingsFileName } from './settings/files.ts';
import { readAudioSchema } from './settings/schema.ts';
import { SettingsStore } from './settings/store.ts';
import { openBrowser, webUiFolder } from './web-ui.ts';

/** piano-lab's version: the web server package's. */
function version(): string {
    const file = join(import.meta.dirname, '..', 'package.json');
    const manifest = JSON.parse(readFileSync(file, 'utf8')) as { version: string };
    return manifest.version;
}

/** How `runWebServer` runs; the defaults are piano-lab's own. */
export interface RunOptions {
    /** The port to listen on. */
    port?: number;
    /** Whether to open the web UI in the browser once listening. */
    browser?: boolean;
    /** The audio service to run (`audioServiceCommand()`'s by default). */
    command?: Command;
}

/** Runs the web server until it's stopped. Returns the exit code. */
export async function runWebServer(options: RunOptions = {}): Promise<number> {
    const { port = defaultPort, browser = true } = options;
    const log = consoleLog();
    const command = options.command ?? audioServiceCommand();
    if ('problem' in command) {
        log.error(command.problem);
        return 1;
    }

    const hub = new LiveHub();
    // The web server's own warnings and errors (e.g. the audio service stopping unexpectedly)
    // reach the web UI's log too, as the audio service's do.
    const consoleOnly = log;
    const shared: Log = {
        info: consoleOnly.info,
        warn: (message) => {
            consoleOnly.warn(message);
            hub.log('warning', message);
        },
        error: (message) => {
            consoleOnly.error(message);
            hub.log('error', message);
        },
    };
    const webUi = webUiFolder();
    if ('problem' in webUi) {
        shared.warn(webUi.problem);
    }

    // The settings file lives next to the audio service's program, in the install folder. The
    // audio service says what its part of the file holds; without that, the file can't be read.
    const schema = await readAudioSchema(command.file);
    if ('problem' in schema) {
        shared.error(
            `${schema.problem}; using the built-in settings, and not reading the settings file`,
        );
    }
    const audioSchema = 'problem' in schema ? undefined : schema;
    const audioSections = new Set(audioSchema?.sections.map((section) => section.name) ?? []);
    const settings = await SettingsStore.open({
        file: join(dirname(command.file), settingsFileName),
        schema: audioSchema,
        log: shared,
        apply: (changes) => audio.request('settings.set', changes),
    });
    hub.setSettings(settings.values());

    const audio: AudioService = new AudioService({
        command,
        log: shared,
        settings: () => settings.valuesOf(audioSections),
        onEvent: (event) => {
            if (event.event === 'log') {
                log.write(event.params.level, event.params.message);
            }
            hub.fromService(event);
        },
        onStateChange: (state) => hub.setState(state),
        // It keeps the built-in value for any setting it can't use: the settings layer keeps
        // what it really started with, so the file is saved with that.
        onReady: (_version, started) => settings.record(started),
    });

    let stopping: Promise<void> | undefined;
    const stop = () => {
        stopping ??= (async () => {
            log.info('piano-lab is stopping');
            await audio.stop();
            await settings.flush();
            await app.close();
            log.info('piano-lab has stopped');
        })();
        return stopping;
    };

    const app = await buildServer({
        audio,
        settings,
        hub,
        log: shared,
        version: version(),
        onStop: () => void stop(),
        webUi,
    });
    try {
        await app.listen({ host: 'localhost', port });
    } catch (error) {
        const inUse = (error as NodeJS.ErrnoException).code === 'EADDRINUSE';
        log.error(
            inUse
                ? `port ${port} is already in use: is piano-lab already running? (${paths.status})`
                : `couldn't listen on port ${port}: ${String(error)}`,
        );
        return 1;
    }
    const url = `http://localhost:${port}`;
    log.info(`piano-lab ${version()} is listening on ${url}`);
    if (browser && 'folder' in webUi) {
        openBrowser(url, (problem) => log.warn(problem));
    }

    // SIGHUP is closing the console window, on Windows: there's a moment to save before it ends.
    for (const signal of ['SIGINT', 'SIGTERM', 'SIGBREAK', 'SIGHUP'] as const) {
        process.on(signal, () => void stop());
    }
    // A start that fails is logged by the audio service, and retried; one cut short by stopping
    // isn't a problem at all.
    audio.start().catch(() => {});

    await new Promise<void>((resolve) => app.server.once('close', resolve));
    await stopping;
    return 0;
}
