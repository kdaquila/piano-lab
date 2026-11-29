// test:analysis: builds piano-lab, then runs the sound analysis's tests and the sound-quality
// tests, which render with piano-lab and measure the result.

import { test } from './tools.ts';
import { noArgs, runTask } from '../lib/run.ts';

await runTask(async (args) => {
    noArgs(args);
    await test();
});
