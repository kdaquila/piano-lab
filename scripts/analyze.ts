// analyze <file.wav> [options]: measures a WAV file (e.g. from `npm run render`) note by note,
// prints the measurements as JSON and draws its spectrogram next to it (see docs/rendering.md).
// Paths are relative to the folder npm was run from.

import { uvRun } from './analysis/tools.ts';
import { runTask, userCwd } from './lib/run.ts';

await runTask((args) => uvRun(['piano-lab-analyze', ...args], { cwd: userCwd }));
