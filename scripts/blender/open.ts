// blender <model> [file.blend] [options]: opens a cabinet model in Blender, built by the scripts
// in docs/hardware/blender (see docs/hardware/README.md). With a .blend file, opens that file as
// it was saved, with the Piano tab. With --report, --render or --inspect, runs headless instead:
// the options are listed in docs/hardware/blender/main.py. Paths are relative to the folder npm
// was run from.
//
// Blender is found through the BLENDER environment variable (the path to blender.exe), or as the
// newest "Blender x.y" folder under Program Files\Blender Foundation.

import { existsSync, readdirSync } from 'node:fs';
import { join, resolve } from 'node:path';
import { repoRoot, run, runTask, TaskError, userCwd } from '../lib/run.ts';

const MODELS = ['grand'];
const HEADLESS = new Set(['--report', '--render', '--inspect', '--save']);
// Options whose value is a path, resolved against the folder npm was run from.
const PATH_OPTIONS = new Set(['--render', '--save']);

function findBlender(): string {
    const fromEnv = process.env['BLENDER'];
    if (fromEnv !== undefined && fromEnv !== '') {
        if (!existsSync(fromEnv))
            throw new TaskError(`BLENDER is set to ${fromEnv}, which doesn't exist.`);
        return fromEnv;
    }
    const base = join(process.env['ProgramFiles'] ?? 'C:\\Program Files', 'Blender Foundation');
    const versions = existsSync(base)
        ? readdirSync(base)
              .map((name) => ({ name, match: /^Blender (\d+)\.(\d+)$/.exec(name) }))
              .filter((v) => v.match !== null && existsSync(join(base, v.name, 'blender.exe')))
              .map((v) => ({
                  name: v.name,
                  major: Number(v.match?.[1]),
                  minor: Number(v.match?.[2]),
              }))
              .toSorted((a, b) => b.major - a.major || b.minor - a.minor)
        : [];
    const newest = versions[0];
    if (newest === undefined) {
        throw new TaskError(
            'Blender was not found under Program Files\\Blender Foundation. Install Blender 5.3 ' +
                'or newer, or set BLENDER to the path of blender.exe.',
        );
    }
    if (newest.major < 5 || (newest.major === 5 && newest.minor < 3)) {
        throw new TaskError(
            `The newest Blender found is ${newest.name}; the models need 5.3 or newer.`,
        );
    }
    return join(base, newest.name, 'blender.exe');
}

await runTask(async (args) => {
    const [model, ...rest] = args;
    if (model === undefined || !MODELS.includes(model)) {
        throw new TaskError(
            `Name the model: npm run blender -- <${MODELS.join('|')}> [file.blend] [options]`,
        );
    }
    let file: string | undefined;
    const options: string[] = [];
    for (let i = 0; i < rest.length; i++) {
        const arg = rest[i] as string;
        if (arg.endsWith('.blend') && file === undefined && !PATH_OPTIONS.has(rest[i - 1] ?? '')) {
            file = resolve(userCwd, arg);
            if (!existsSync(file)) throw new TaskError(`No such file: ${file}`);
        } else if (PATH_OPTIONS.has(rest[i - 1] ?? '')) {
            options.push(resolve(userCwd, arg));
        } else {
            options.push(arg);
        }
    }
    const headless = options.some((o) => HEADLESS.has(o));
    if (options.includes('--inspect') && file === undefined) {
        throw new TaskError('--inspect needs a .blend file to inspect.');
    }
    const blender = findBlender();
    const script = join(repoRoot, 'docs', 'hardware', 'blender', 'main.py');
    const blenderArgs = [
        ...(headless ? ['--background', '--factory-startup'] : []),
        ...(file !== undefined ? [file] : []),
        '--python-exit-code',
        '1',
        '--python',
        script,
        '--',
        model,
        ...options,
    ];
    return run(blender, blenderArgs, { env: process.env });
});
