// A stand-in for `piano-lab-audio run`, for the web server's tests: speaks the service pipe like
// the real one, with no devices. Like the real one, it refuses every request until
// `settings.init` has given it its settings. Its first argument picks how it behaves:
//   normal       ready at once; answers requests; stops when its input ends
//   crash        ready, takes its settings, then stops with exit code 3 and two lines on stderr,
//                the last unended
//   refuses      ready; refuses its settings
//   bad-reply    ready; answers `status` with something that isn't a status
//   silent       never gets ready and never answers
//   stubborn     ready; ignores the end of its input (has to be killed)
//   deaf         ready; takes its settings, then never reads its input again, so what's sent to
//                it piles up (has to be killed)

import { createInterface } from 'node:readline';

const mode = process.argv[2] ?? 'normal';
const write = (message: object) =>
    process.stdout.write(`${JSON.stringify({ jsonrpc: '2.0', ...message })}\n`);
const event = (method: string, params: object) => write({ method, params });

const status = {
    audioType: 'Windows Audio',
    audioOutput: 'Speakers',
    sampleRate: 48000,
    bufferSize: 480,
    midiInputs: [],
    recording: false,
    lateBlocks: 0,
    load: { peak: 0, average: 0 },
};
let settings: Record<string, unknown> = { 'string.gain': 0.25, 'tuning.a4Hz': 440 };
let started = false;

if (mode !== 'silent') {
    event('log', { level: 'info', message: 'starting', problem: false });
    event('ready', { version: '0.0.0-test', maxLineBytes: 65_536 });
}
if (mode === 'stubborn' || mode === 'deaf') {
    setInterval(() => {}, 1000);
}

const lines = createInterface({ input: process.stdin });
lines.on('line', (line) => {
    if (mode === 'silent') return;
    const request = JSON.parse(line) as {
        id?: number;
        method: string;
        params?: Record<string, unknown>;
    };
    const { id, method, params = {} } = request;
    const reply = (result: unknown) => write({ id, result });
    const fail = (code: number, message: string) =>
        write({ id: id ?? null, error: { code, message } });
    if (method === 'settings.init') {
        if (mode === 'refuses') {
            return fail(-32000, 'string.gain: 7 is outside 0-1');
        }
        started = true;
        settings = { ...settings, ...params };
        reply(settings);
        event('settings', { values: settings });
        if (mode === 'crash') {
            // Once stdout is written (pipes are asynchronous on Windows), so nothing is lost.
            process.stdout.write('', () =>
                process.stderr.write('something broke\nat the very end', () => process.exit(3)),
            );
        }
        if (mode === 'deaf') {
            lines.pause();
            process.stdin.pause();
        }
        return;
    }
    if (!started) {
        return id === undefined
            ? undefined
            : fail(-32000, 'not started yet: waiting for settings.init');
    }
    switch (method) {
        case 'status':
            return reply(mode === 'bad-reply' ? { nope: true } : status);
        case 'settings.set':
            if (typeof params['string.gain'] === 'number' && params['string.gain'] > 1) {
                return fail(-32000, 'string.gain: 7 is out of range (0 to 1)');
            }
            settings = { ...settings, ...params };
            reply(settings);
            return event('settings', { values: settings });
        case 'note.on':
            event('played', { notes: [{ key: params['key'], velocity: params['velocity'] }] });
            return event('keys', { keys: [params['key']] });
        case 'note.off':
            return event('keys', { keys: [] });
        case 'pedal':
            return event('pedal', { down: params['down'] });
        default:
            return fail(-32601, `unknown method '${method}'`);
    }
});
lines.on('close', () => {
    if (mode === 'stubborn') return;
    event('log', { level: 'info', message: 'stopped', problem: false });
    process.exit(0);
});
