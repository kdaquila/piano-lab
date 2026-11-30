// lint:analysis: lints the Python with ruff, and checks its types with mypy.

import { lint } from './tools.ts';
import { noArgs, runTask } from '../lib/run.ts';

await runTask(async (args) => {
    noArgs(args);
    await lint();
});
