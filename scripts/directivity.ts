// directivity [-o <folder>]: builds piano-lab, works out where its sound goes with the lid off and
// on its full stick (step 8.3), and writes directivity.json and directivity.png, drawn band by
// band, into `directivity/` or the folder -o names. See docs/rendering.md. Paths are relative to
// the folder npm was run from.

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
    return uvRun(['piano-lab-directivity', ...args], { cwd: userCwd, env });
});
