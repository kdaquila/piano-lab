// benchmark: what a voice costs. Builds the voice-cost benchmark optimised, runs it, and compares
// it with the stored baseline, as the gate does (see benchmarking.ts).
//
//   npm run benchmark                compare with the baseline; fails when it got slower
//   npm run benchmark -- --update    store this run as the new baseline

import { buildEnv } from './cmake.ts';
import { compareWithBaseline, runBenchmark, writeBaseline } from './benchmarking.ts';
import { runTask, stage, TaskError } from '../lib/run.ts';

await runTask(async (args) => {
    const update = args.length === 1 && args[0] === '--update';
    if (args.length > 0 && !update) {
        throw new TaskError(`Expected nothing or --update, got: ${args.join(' ')}`);
    }
    const env = await buildEnv();
    const results = await runBenchmark(env);
    await stage('Voice cost', async () => {
        if (update) {
            writeBaseline(results);
        } else {
            compareWithBaseline(results);
        }
    });
});
