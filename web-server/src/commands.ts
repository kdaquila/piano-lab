// The `piano-lab` command's commands (cli.ts runs them): starts piano-lab, and talks to a running
// one through the web API.
//   piano-lab start          run piano-lab (the web server and the audio service) until stopped
//   piano-lab stop           stop a running piano-lab
//   piano-lab status         show what a running piano-lab has open
//   piano-lab render ...     render a music file to WAV: reads the settings, and hands both to
//                            the audio service's program
//   piano-lab losses ...     print where each key's partials lose their energy, as JSON
//   piano-lab directivity .. print where the piano's sound goes, by octave band, as JSON

import { spawn } from 'node:child_process';
import { dirname, join } from 'node:path';
import { Compile } from 'typebox/compile';
import { ErrorReply, Status, defaultPort, paths } from '@piano-lab/web-api';
import { audioServiceProgram } from './audio-service.ts';
import { runWebServer } from './main.ts';
import { settingsFileName } from './settings/files.ts';
import { renderSettings } from './settings/render.ts';
import { readAudioSchema } from './settings/schema.ts';
import { portInFile } from './settings/server-schema.ts';

/** The command's help text. */
export const usage = `usage: piano-lab <command> [options]

piano-lab, a physically modelled piano.

commands:
  start           run piano-lab until Ctrl+C or 'piano-lab stop': plays the piano from your MIDI
                  keyboard, serves the web UI and the web API on http://localhost:${defaultPort}
                  (or the port in settings.toml), and opens the web UI in your browser
  stop            stop the piano-lab that's running
  status          show what the running piano-lab has open
  render <input> [-o <output.wav>] [--sample-rate <hz>] [--settings <file>]
                  render a MIDI or MusicXML file to a WAV file, with no audio device
                  ('piano-lab render --help' for more)
  losses [--settings <file>]
                  print, as JSON, where each key's first 8 partials lose their energy, in dB/s
  directivity [--settings <file>]
                  print, as JSON, how strongly the piano sends each octave band each way, with
                  its lid as the settings have it
  help            show this
`;

/** Where a running piano-lab answers, on `port`. */
function baseUrl(port: number): string {
    return `http://localhost:${port}`;
}

const statusChecker = Compile(Status);
const errorChecker = Compile(ErrorReply);

/** Why a request to a running piano-lab failed, for people. */
function failure(error: unknown): string {
    const cause = error instanceof Error && error.cause instanceof Error ? error.cause : error;
    const code = (cause as NodeJS.ErrnoException | undefined)?.code;
    return code === 'ECONNREFUSED'
        ? "piano-lab isn't running"
        : `couldn't reach piano-lab: ${cause instanceof Error ? cause.message : String(cause)}`;
}

/** The message of an error reply, or the HTTP status when it isn't one. */
async function errorMessage(response: Response): Promise<string> {
    const body: unknown = await response.json().catch(() => undefined);
    return errorChecker.Check(body) ? body.error.message : `HTTP ${response.status}`;
}

/** Describes a status for people, one fact per line. */
export function describeStatus(status: Status): string {
    const lines = [`piano-lab ${status.version}: the audio service is ${status.audioService}`];
    const audio = status.audio;
    if (audio === null && status.audioService === 'running') {
        lines.push("audio: the audio service didn't answer; it may be stuck");
    }
    if (audio !== null) {
        lines.push(
            audio.audioOutput === ''
                ? 'audio: no output open'
                : `audio: ${audio.audioOutput} (${audio.audioType}), ${audio.sampleRate} Hz, ${audio.bufferSize}-sample blocks`,
            `MIDI: ${audio.midiInputs.length === 0 ? 'no inputs open' : audio.midiInputs.join(', ')}`,
            `recording: ${audio.recording ? 'yes' : 'no'}`,
            `load: ${Math.round(audio.load.peak * 100)}% at its busiest, ${Math.round(audio.load.average * 100)}% on average, over the last second`,
            `glitches: ${audio.lateBlocks} late block${audio.lateBlocks === 1 ? '' : 's'}${audio.driverXruns === undefined ? '' : `, ${audio.driverXruns} counted by the driver`}`,
        );
    }
    return lines.join('\n');
}

/** `piano-lab status`: 0 when piano-lab is running, 1 when it isn't. */
async function showStatus(port: number): Promise<number> {
    let response: Response;
    try {
        response = await fetch(`${baseUrl(port)}${paths.status}`);
    } catch (error) {
        console.error(failure(error));
        return 1;
    }
    const body: unknown = await response.json().catch(() => undefined);
    if (errorChecker.Check(body)) {
        console.error(`piano-lab couldn't say: ${body.error.message}`);
        return 1;
    }
    if (!response.ok || !statusChecker.Check(body)) {
        console.error(
            `piano-lab answered oddly (HTTP ${response.status}); is something else on port ${port}?`,
        );
        return 1;
    }
    console.log(describeStatus(body));
    return 0;
}

/** `piano-lab stop`: asks the running piano-lab to stop. 0 when it's stopping or wasn't running. */
async function stop(port: number): Promise<number> {
    let response: Response;
    try {
        response = await fetch(`${baseUrl(port)}${paths.stop}`, { method: 'POST' });
    } catch (error) {
        const message = failure(error);
        console.log(message);
        return message === "piano-lab isn't running" ? 0 : 1;
    }
    if (!response.ok) {
        console.error(`piano-lab didn't stop: ${await errorMessage(response)}`);
        return 1;
    }
    console.log('piano-lab is stopping');
    return 0;
}

/**
 * The arguments for the renderer, with `--settings <file>` taken out: the file it names, or none.
 * Returns why not when `--settings` has no file name, or comes twice.
 */
export function takeSettingsOption(
    args: readonly string[],
): { rest: string[]; file: string | undefined } | { error: string } {
    const rest = [...args];
    const at = rest.indexOf('--settings');
    if (at === -1) {
        return { rest, file: undefined };
    }
    const file = rest[at + 1];
    if (file === undefined) {
        return { error: '--settings needs a file name' };
    }
    rest.splice(at, 2);
    if (rest.includes('--settings')) {
        return { error: '--settings can only be given once' };
    }
    return { rest, file };
}

/**
 * The settings for the audio service's program at `programFile`, read with the settings layer
 * from `file` (or, with none, the install folder's settings.toml), as the JSON its
 * `--settings-stdin` takes; or why they can't be read.
 */
async function settingsInput(
    programFile: string,
    file: string | undefined,
): Promise<{ input: string } | { error: string }> {
    const schema = await readAudioSchema(programFile);
    if ('problem' in schema) {
        return { error: schema.problem };
    }
    const installFile = join(dirname(programFile), settingsFileName);
    const settings = await renderSettings(file, installFile, schema);
    if ('error' in settings) {
        return { error: settings.error };
    }
    return { input: JSON.stringify(settings) };
}

/** Runs the audio service's program at `programFile` with `args`, `input` on its stdin. */
function runProgram(programFile: string, args: readonly string[], input: string): Promise<number> {
    return new Promise((resolve) => {
        const child = spawn(programFile, args, { stdio: ['pipe', 'inherit', 'inherit'] });
        // A program that stops early (e.g. for a bad argument) reports why; writing to it may fail.
        child.stdin.on('error', () => {});
        child.stdin.end(input);
        child.on('error', (error) => {
            console.error(`error: couldn't run ${programFile}: ${error.message}`);
            resolve(1);
        });
        child.on('close', (code) => resolve(code ?? 1));
    });
}

/**
 * `piano-lab render ...`: reads the settings with the settings layer (`--settings <file>`, or the
 * install folder's settings.toml), then runs the audio service's own `render` with the rest of
 * the arguments, handing it the settings on its stdin. Returns its exit code.
 */
async function render(args: readonly string[]): Promise<number> {
    const program = audioServiceProgram();
    if ('problem' in program) {
        console.error(`error: ${program.problem}`);
        return 1;
    }
    const help = args.includes('-h') || args.includes('--help');
    const taken = takeSettingsOption(args);
    if ('error' in taken && !help) {
        console.error(`error: ${taken.error}`);
        return 1;
    }
    let input = '';
    // The renderer's help describes piano-lab render's own options, --settings included; asked
    // for alongside them, only the help is shown.
    let renderArgs = help ? ['--help'] : [...args];
    if (!help && 'rest' in taken) {
        const settings = await settingsInput(program.file, taken.file);
        if ('error' in settings) {
            console.error(`error: ${settings.error}`);
            return 1;
        }
        input = settings.input;
        renderArgs = [...taken.rest, '--settings-stdin'];
    }
    return runProgram(program.file, ['render', ...renderArgs], input);
}

/**
 * `piano-lab losses [--settings <file>]` and `piano-lab directivity [--settings <file>]`: read the
 * settings as `render` does, then run the audio service's own command of that name, which prints
 * JSON: where each key's partials lose their energy (step 7.3), or where the piano's sound goes
 * (step 8.3). Returns its exit code.
 */
async function printWithSettings(
    command: 'losses' | 'directivity',
    args: readonly string[],
): Promise<number> {
    const program = audioServiceProgram();
    if ('problem' in program) {
        console.error(`error: ${program.problem}`);
        return 1;
    }
    if (args.includes('-h') || args.includes('--help')) {
        console.log(usage);
        return 0;
    }
    const taken = takeSettingsOption(args);
    if ('error' in taken) {
        console.error(`error: ${taken.error}`);
        return 1;
    }
    if (taken.rest.length > 0) {
        console.error(`error: '${command}' takes only --settings <file>\n\n${usage}`);
        return 1;
    }
    const settings = await settingsInput(program.file, taken.file);
    if ('error' in settings) {
        console.error(`error: ${settings.error}`);
        return 1;
    }
    return runProgram(program.file, [command, '--settings-stdin'], settings.input);
}

/** The port settings.toml says piano-lab listens on (`[server] port`), or the built-in one. */
async function settingsPort(): Promise<number> {
    const program = audioServiceProgram();
    return 'problem' in program
        ? defaultPort
        : portInFile(join(dirname(program.file), settingsFileName));
}

/**
 * Runs the command line (without the program's name) and returns the exit code. `port` is where
 * piano-lab listens; by default, the port in settings.toml (tests give another).
 */
export async function runCli(args: readonly string[], port?: number): Promise<number> {
    const [command, ...rest] = args;
    const noArguments = (run: () => Promise<number>) => {
        if (rest.length > 0) {
            console.error(`error: '${command}' takes no arguments\n\n${usage}`);
            return Promise.resolve(1);
        }
        return run();
    };
    switch (command) {
        case 'start':
            return noArguments(() => runWebServer(port === undefined ? {} : { port }));
        case 'stop':
            return noArguments(async () => stop(port ?? (await settingsPort())));
        case 'status':
            return noArguments(async () => showStatus(port ?? (await settingsPort())));
        case 'render':
            return render(rest);
        case 'losses':
        case 'directivity':
            return printWithSettings(command, rest);
        case 'help':
        case '-h':
        case '--help':
            console.log(usage);
            return 0;
        case undefined:
            console.error(usage);
            return 1;
        default:
            console.error(`error: unknown command '${command}'\n\n${usage}`);
            return 1;
    }
}
