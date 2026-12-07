// references [--cache <folder>]: fetches real pianos' recordings, the reference the piano is
// measured against (step 7.1), into a cache beside the repository; a second run fetches nothing.
// See docs/rendering.md.

import { uvRun } from './analysis/tools.ts';
import { runTask, userCwd } from './lib/run.ts';

await runTask((args) => uvRun(['piano-lab-references', ...args], { cwd: userCwd }));
