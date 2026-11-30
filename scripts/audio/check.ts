// check:audio: the quality gate for the C++ (the sound engine and the audio service). Formatting
// (checked, never changed), the dev build and tests, clang-tidy, the sound engine's build and tests
// under AddressSanitizer, the voice-cost benchmark against its baseline, then a short run of each
// fuzz target (npm run fuzz runs them longer).
// Stops at the first failing stage.

import { compareWithBaseline, runBenchmark } from './benchmarking.ts';
import { build, buildEnv, test } from './cmake.ts';
import { runFuzzers, fuzzTargets, smokeSeconds } from './fuzzing.ts';
import { format, lint, requireLlvm } from './llvm.ts';
import { noArgs, runTask, stage } from '../lib/run.ts';

await runTask(async (args) => {
    noArgs(args);
    const env = await buildEnv();
    await requireLlvm(env);
    await stage('Format check (clang-format)', () => format(env, false));
    await build(env, 'dev');
    await test(env, 'dev');
    await stage('Lint (clang-tidy)', () => lint(env));
    await build(env, 'asan');
    await test(env, 'asan');
    const results = await runBenchmark(env);
    await stage('Voice cost (benchmark)', async () => compareWithBaseline(results));
    await build(env, 'fuzz');
    await stage(`Fuzz (${smokeSeconds} s each)`, () =>
        runFuzzers(env, fuzzTargets, smokeSeconds, false),
    );
});
