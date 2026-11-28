// fuzz: builds the audio service's fuzz targets (the `fuzz` preset) and runs each one, all at
// once, for a while (docs/security.md, "Fuzz tests").
//
//   npm run fuzz                         every target for 5 minutes
//   npm run fuzz -- 60                   every target for 60 seconds
//   npm run fuzz -- 600 fuzz_midi        one target for 10 minutes

import { build, buildEnv } from './cmake.ts';
import { defaultSeconds, fuzzTargets, runFuzzers, type FuzzTarget } from './fuzzing.ts';
import { runTask, stage, TaskError } from '../lib/run.ts';

await runTask(async (args) => {
    const [first, ...rest] = args;
    const seconds = first === undefined ? defaultSeconds : Number(first);
    if (!Number.isInteger(seconds) || seconds < 1) {
        throw new TaskError(`Expected the number of seconds first, got: ${first}`);
    }
    const targets = rest.length === 0 ? fuzzTargets : rest.map(targetNamed);
    const env = await buildEnv();
    await build(env, 'fuzz');
    await stage(`Fuzz (${seconds} s each)`, () => runFuzzers(env, targets, seconds, true));
});

/** The fuzz target called `name`. */
function targetNamed(name: string): FuzzTarget {
    const target = fuzzTargets.find((t) => t === name);
    if (target === undefined) {
        throw new TaskError(`Unknown fuzz target "${name}". They are: ${fuzzTargets.join(', ')}.`);
    }
    return target;
}
