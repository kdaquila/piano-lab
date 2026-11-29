// render <input> [options]: builds the C++ (dev) and the TypeScript, then runs `piano-lab render`,
// which reads the settings and renders a music file to WAV (see docs/rendering.md). Paths are
// relative to the folder npm was run from.

import { join } from 'node:path';
import { build as buildAudio, buildEnv } from './audio/cmake.ts';
import { repoRoot, run, runTask, userCwd } from './lib/run.ts';
import { build as buildWeb } from './web/tools.ts';

await runTask(async (args) => {
    await buildAudio(await buildEnv(), 'dev');
    await buildWeb();
    console.log('');
    const command = join(repoRoot, 'web-server', 'bin', 'piano-lab.js');
    return run(process.execPath, [command, 'render', ...args], { env: process.env, cwd: userCwd });
});
