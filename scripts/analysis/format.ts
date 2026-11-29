// format:analysis: reformats the Python with ruff.

import { format } from './tools.ts';
import { noArgs, runTask } from '../lib/run.ts';

await runTask(async (args) => {
    noArgs(args);
    await format(true);
});
