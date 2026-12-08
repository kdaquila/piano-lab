// fit [-o <folder>] [--cache <folder>] [--budget <renders>] [--sensitivity | --grid <a> <b>]: builds
// piano-lab and fits its tone settings, within physical bounds, to the real pianos' recordings that
// `npm run references` fetched (step 7.5): renders the compared notes over and over, measuring each
// try as `npm run compare` does. Writes fitted.toml (the settings found), fitted.json and
// trials.jsonl; with --sensitivity, instead maps what each setting moves (sensitivity.md); with
// --grid, scores a grid of two settings (grid.md). See
// docs/rendering.md. Paths are relative to the folder npm was run from.

import { join } from 'node:path';
import { uvRun } from './analysis/tools.ts';
import { build as buildAudio, buildEnv, programPath } from './audio/cmake.ts';
import { repoRoot, runTask, userCwd } from './lib/run.ts';
import { build as buildWeb } from './web/tools.ts';

await runTask(async (args) => {
    await buildAudio(await buildEnv(), 'dev');
    await buildWeb();
    console.log('');
    const env = {
        ...process.env,
        PIANO_LAB_NODE: process.execPath,
        PIANO_LAB_COMMAND: join(repoRoot, 'web-server', 'bin', 'piano-lab.js'),
        PIANO_LAB_AUDIO: programPath('dev'),
    };
    return uvRun(['piano-lab-fit', ...args], { cwd: userCwd, env });
});
