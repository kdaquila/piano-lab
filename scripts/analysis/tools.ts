// The sound analysis's tools: everything Python, run by uv in the analysis project's own
// environment (analysis/.venv), exactly as analysis/uv.lock pins it. uv fetches Python itself.

import { join } from 'node:path';
import { build as buildAudio, buildEnv } from '../audio/cmake.ts';
import { exec, repoRoot, requirePrograms, run, stage, type RunOptions } from '../lib/run.ts';
import { build as buildWeb } from '../web/tools.ts';

/** The analysis project: its pyproject.toml, uv.lock and code. */
export const analysisRoot = join(repoRoot, 'analysis');

/** `uv run` with the analysis project's locked environment: refuses a lock file that's out of date. */
function uvRunArgs(args: readonly string[]): string[] {
    return ['run', '--project', analysisRoot, '--locked', ...args];
}

/** Runs a command in the analysis environment and returns its exit code. */
export function uvRun(args: readonly string[], options: Partial<RunOptions> = {}): Promise<number> {
    requirePrograms(['uv'], process.env);
    return run('uv', uvRunArgs(args), { env: process.env, cwd: analysisRoot, ...options });
}

/** Runs a command in the analysis environment, and throws if it fails. */
function uvExec(args: readonly string[], env: NodeJS.ProcessEnv = process.env): Promise<void> {
    requirePrograms(['uv'], env);
    return exec('uv', uvRunArgs(args), { env, cwd: analysisRoot });
}

/** Formats the Python with ruff: rewrites the files when `write`, otherwise only checks them. */
export function format(write: boolean): Promise<void> {
    const name = write ? 'Format (ruff)' : 'Format check (ruff)';
    return stage(name, () => uvExec(['ruff', 'format', ...(write ? [] : ['--check']), '.']));
}

/** Lints the Python with ruff, then checks its types with mypy (strict). */
export async function lint(): Promise<void> {
    await stage('Lint (ruff)', () => uvExec(['ruff', 'check', '.']));
    await stage('Type check (mypy)', () => uvExec(['mypy']));
}

/**
 * Runs the tests: the analysis's own, and the sound-quality tests, which play the real piano-lab.
 * Builds piano-lab first (the dev preset and the web server), and tells the tests where it is.
 */
export async function test(): Promise<void> {
    await buildAudio(await buildEnv(), 'dev');
    await buildWeb();
    const env = {
        ...process.env,
        PIANO_LAB_NODE: process.execPath,
        PIANO_LAB_COMMAND: join(repoRoot, 'web-server', 'bin', 'piano-lab.js'),
    };
    await stage('Tests (pytest)', () => uvExec(['pytest', '-q'], env));
}
