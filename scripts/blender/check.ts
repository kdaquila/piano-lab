// check:blender: the quality gate for the Blender model scripts (docs/hardware/blender), without
// Blender: formatting (checked, never changed), lint, then types against the stubs of Blender's
// API. Stops at the first failing stage. Needs uv.

import { format, lint, typecheck } from './tools.ts';
import { noArgs, runTask } from '../lib/run.ts';

await runTask(async (args) => {
    noArgs(args);
    await format(false);
    await lint();
    await typecheck();
});
