// check:analysis: the quality gate for the Python (the sound analysis). Formatting (checked, never
// changed), ruff and mypy, then the tests, the sound-quality ones included. Stops at the first
// failing stage.

import { format, lint, test } from './tools.ts';
import { noArgs, runTask } from '../lib/run.ts';

await runTask(async (args) => {
    noArgs(args);
    await format(false);
    await lint();
    await test();
});
