// test:audio [preset]: builds, then runs the tests. The preset is dev by default.

import { build, buildEnv, parsePreset, test } from './cmake.ts';
import { runTask, TaskError } from '../lib/run.ts';

await runTask(async (args) => {
    const preset = parsePreset(args);
    if (preset === 'fuzz') {
        throw new TaskError(
            'The fuzz preset has fuzz targets, not tests: run them with npm run fuzz.',
        );
    }
    const env = await buildEnv();
    await build(env, preset);
    await test(env, preset);
});
