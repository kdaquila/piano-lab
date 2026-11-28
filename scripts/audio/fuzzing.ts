// Running the audio service's fuzz targets (audio-service/fuzz), built by the `fuzz` preset.
// Each target runs for a while from its corpus: the inputs found so far that reach new code. The
// seeds in the repo start it off; what a run finds is kept in build/fuzz/corpus, so the next run
// starts where this one stopped. An input that crashes a target is saved in build/fuzz/crashes.

import { existsSync, mkdirSync, mkdtempSync, readdirSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { styleText } from 'node:util';
import { buildDir } from './cmake.ts';
import { capture, type Env, mapLimited, repoRoot, TaskError } from '../lib/run.ts';

/** Every fuzz target (audio-service/fuzz/CMakeLists.txt). */
export const fuzzTargets = ['fuzz_pipe', 'fuzz_settings', 'fuzz_midi', 'fuzz_musicxml'] as const;
export type FuzzTarget = (typeof fuzzTargets)[number];

/** How long `npm run check` runs each target: a smoke run, to catch what's easy to find. */
export const smokeSeconds = 10;

/** How long `npm run fuzz` runs each target unless told otherwise. */
export const defaultSeconds = 300;

/** Where a target's seeds are kept, in the repo. */
function seedDir(target: FuzzTarget): string {
    return join(repoRoot, 'audio-service', 'fuzz', 'seeds', target);
}

/** Where a target's corpus grows between runs. */
function corpusDir(target: FuzzTarget): string {
    return join(buildDir('fuzz'), 'corpus', target);
}

/** Where crashing inputs are saved. */
export const crashDir = join(buildDir('fuzz'), 'crashes');

/** A target's program. */
function programPath(target: FuzzTarget): string {
    return join(buildDir('fuzz'), 'audio-service', 'fuzz', `${target}.exe`);
}

/** The last line of libFuzzer's output that reports progress, e.g. `#12345 DONE cov: 812 ...`. */
function lastStats(output: string): string {
    const lines = output.split(/\r?\n/).filter((line) => /^#\d+/.test(line));
    return lines.at(-1)?.trim() ?? '(no stats)';
}

/** The number of files in `dir`, or 0 when there's no such folder. */
function fileCount(dir: string): number {
    return existsSync(dir) ? readdirSync(dir).length : 0;
}

/**
 * Runs each target for `seconds`, all at once (one core each), and throws if any fails.
 * `keepCorpus`: start from build/fuzz/corpus and add what's found to it (`npm run fuzz`), or start
 * from the seeds alone and keep nothing (a smoke run in `npm run check`). The smoke run leaves the
 * corpus out on purpose: libFuzzer replays every input it's given before its time limit counts, and
 * the corpus grows with every `npm run fuzz`. Crashes stay covered, since each one becomes a seed.
 */
export async function runFuzzers(
    env: Env,
    targets: readonly FuzzTarget[],
    seconds: number,
    keepCorpus: boolean,
): Promise<void> {
    mkdirSync(crashDir, { recursive: true });
    const scratch = mkdtempSync(join(tmpdir(), 'piano-lab-fuzz-'));
    try {
        const results = await mapLimited(targets, targets.length, async (target) => {
            // libFuzzer writes new inputs into the first folder and only reads the others.
            const writable = keepCorpus ? corpusDir(target) : join(scratch, target);
            mkdirSync(writable, { recursive: true });
            const folders = [writable, seedDir(target)];
            const result = await capture(
                programPath(target),
                [
                    `-max_total_time=${seconds}`,
                    // An input that takes this long is a hang: a bug too.
                    '-timeout=10',
                    '-rss_limit_mb=2048',
                    `-artifact_prefix=${join(crashDir, `${target}-`)}`,
                    ...folders.filter((folder) => existsSync(folder)),
                ],
                { env },
            );
            return { target, ...result };
        });
        let failed = 0;
        for (const { target, code, stderr } of results) {
            if (code === 0) {
                console.log(
                    `${styleText('green', 'ok')}    ${target}: ${lastStats(stderr)} (corpus: ${fileCount(corpusDir(target))} inputs)`,
                );
            } else {
                failed += 1;
                console.log(styleText('red', `FAIL  ${target} (exit code ${code}):`));
                console.log(stderr.split(/\r?\n/).slice(-60).join('\n'));
            }
        }
        if (failed > 0) {
            throw new TaskError(
                `${failed} fuzz target(s) failed. The input that did it is in ${crashDir}; ` +
                    'run the target on that file to reproduce it, and add it to the unit tests.',
            );
        }
    } finally {
        rmSync(scratch, { recursive: true, force: true });
    }
}
