// The sound analysis's tools: everything Python, run by uv in the analysis project's own
// environment (analysis/.venv), exactly as analysis/uv.lock pins it. uv fetches Python itself.

import { join } from 'node:path';
import { exec, repoRoot, requirePrograms, run, type RunOptions } from '../lib/run.ts';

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
export function uvExec(args: readonly string[]): Promise<void> {
    requirePrograms(['uv'], process.env);
    return exec('uv', uvRunArgs(args), { env: process.env, cwd: analysisRoot });
}
