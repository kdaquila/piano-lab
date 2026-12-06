// The voice-cost benchmark (step 1.3): builds it optimised (the `benchmark` preset), runs it, and
// compares each case's cost with the stored baseline. Used by `npm run benchmark` and the gate.
//
// The benchmark gives each case's time relative to a reference workload timed in the same run
// (see sound-engine/benchmark/src/voice_benchmark.cpp), so a faster or slower computer moves the
// numbers far less than the code does. The reference does one mode's arithmetic for each partial
// the case sounds, so the relative cost is the cost per partial: more partials cost more time,
// but not more relative cost. The gate fails when a case costs more than `margin` times its
// baseline: the string model got slower. When a change makes it slower on purpose (more work per
// partial, say), `npm run benchmark -- --update` stores the new costs as the baseline, in the same
// PR, so the review sees the cost change.
//
// The strings run faster where the CPU has AVX2 (step 6.1), and the reference doesn't, so the costs
// depend on the vector unit the benchmark ran with. The baseline names the one it was stored with,
// and a run with another isn't compared with it: it's reported, and passes.

import { readFileSync, writeFileSync } from 'node:fs';
import { join } from 'node:path';
import { styleText } from 'node:util';
import { build, buildDir } from './cmake.ts';
import { capture, type Env, repoRoot, TaskError } from '../lib/run.ts';

/** How much a case may cost over its baseline before the gate fails: 25% more. */
export const margin = 1.25;

/** The stored baseline: each case's relative cost, as the benchmark last accepted it. */
export const baselinePath = join(repoRoot, 'sound-engine', 'benchmark', 'baseline.json');

/** One case of a benchmark run. */
interface Case {
    /** The time to render one second, in seconds. */
    seconds: number;
    /** The time relative to the reference workload. */
    relative: number;
    /** How many modes (partials) the case sounds. */
    modes: number;
}

/** What the benchmark program prints. */
interface Results {
    sampleRate: number;
    blockSize: number;
    /** The vector instructions the engine ran with: the widest this CPU has. */
    vectorUnit: string;
    cases: Record<string, Case>;
}

/** The stored baseline file. */
interface Baseline {
    /** The vector unit the costs were measured with. */
    vectorUnit: string;
    /** Each case's relative cost. */
    relative: Record<string, number>;
}

/** Builds the benchmark optimised and runs it. */
export async function runBenchmark(env: Env): Promise<Results> {
    await build(env, 'benchmark');
    const program = join(
        buildDir('benchmark'),
        'sound-engine',
        'benchmark',
        'pianolab_voice_benchmark.exe',
    );
    const result = await capture(program, [], { env });
    if (result.code !== 0) {
        throw new TaskError(`The benchmark failed (exit code ${result.code}): ${result.stderr}`);
    }
    return JSON.parse(result.stdout) as Results;
}

/** The stored baseline, or undefined when there's none yet. */
function readBaseline(): Baseline | undefined {
    try {
        return JSON.parse(readFileSync(baselinePath, 'utf8')) as Baseline;
    } catch {
        return undefined;
    }
}

/**
 * Stores `results` as the baseline. Refuses to replace a baseline measured with another vector
 * unit: every computer with that unit would stop being compared.
 */
export function writeBaseline(results: Results): void {
    const stored = readBaseline();
    if (stored !== undefined && stored.vectorUnit !== results.vectorUnit) {
        throw new TaskError(
            `The baseline was measured with ${stored.vectorUnit}, and this CPU runs the engine ` +
                `with ${results.vectorUnit}: store it on a computer with ${stored.vectorUnit}.`,
        );
    }
    const relative = Object.fromEntries(
        Object.entries(results.cases).map(([name, c]) => [name, Number(c.relative.toFixed(3))]),
    );
    const baseline: Baseline = { vectorUnit: results.vectorUnit, relative };
    writeFileSync(baselinePath, `${JSON.stringify(baseline, null, 4)}\n`);
    console.log(`Stored the baseline in ${baselinePath}.`);
}

/**
 * Prints each case: its time, the share of real time it takes, and its cost against the
 * baseline. Throws when a case costs more than `margin` times its baseline, or has none.
 */
export function compareWithBaseline(results: Results): void {
    const baseline = readBaseline();
    if (baseline !== undefined && typeof baseline.vectorUnit !== 'string') {
        throw new TaskError(
            `The baseline in ${baselinePath} doesn't say which vector unit it was measured ` +
                'with: store it again with `npm run benchmark -- --update`.',
        );
    }
    if (baseline !== undefined && baseline.vectorUnit !== results.vectorUnit) {
        for (const [name, c] of Object.entries(results.cases)) {
            const share = `${(c.seconds * 100).toFixed(2)}% of real time`;
            console.log(`${name}: ${(c.seconds * 1000).toFixed(2)} ms per second (${share})`);
        }
        console.log(
            styleText(
                'yellow',
                `Not compared: the baseline was measured with ${baseline.vectorUnit}, and this ` +
                    `CPU runs the engine with ${results.vectorUnit}.`,
            ),
        );
        return;
    }
    const failures: string[] = [];
    for (const [name, c] of Object.entries(results.cases)) {
        const stored = baseline?.relative[name];
        const share = `${(c.seconds * 100).toFixed(2)}% of real time`;
        const time = `${(c.seconds * 1000).toFixed(2)} ms per second, ${c.modes} partials`;
        if (stored === undefined) {
            console.log(`${name}: ${time} (${share}); no baseline`);
            failures.push(`"${name}" has no baseline`);
            continue;
        }
        const ratio = c.relative / stored;
        const change = `${ratio >= 1 ? '+' : ''}${((ratio - 1) * 100).toFixed(0)}% against the baseline`;
        const line = `${name}: ${time} (${share}), ${change}`;
        if (ratio > margin) {
            console.log(styleText('red', line));
            failures.push(`"${name}" costs ${change}`);
        } else {
            console.log(line);
        }
    }
    if (failures.length > 0) {
        throw new TaskError(
            `The string model got slower: ${failures.join('; ')} (the gate allows ` +
                `+${((margin - 1) * 100).toFixed(0)}%). If that's on purpose, store the new ` +
                'costs with `npm run benchmark -- --update` and say why in the PR.',
        );
    }
}
