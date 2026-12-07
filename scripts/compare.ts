// compare [-o <folder>] [--cache <folder>]: builds piano-lab, renders the compared notes with its
// built-in settings, and measures them beside the real pianos' recordings that `npm run references`
// fetched (step 7.1). Writes comparison.md, comparison.json and losses.json (where each key's
// partials lose their energy, step 7.3). See docs/rendering.md. Paths are relative to the folder
// npm was run from.

import { join } from 'node:path';
import { uvRun } from './analysis/tools.ts';
import { build as buildAudio, buildEnv } from './audio/cmake.ts';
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
    };
    return uvRun(['piano-lab-compare', ...args], { cwd: userCwd, env });
});
