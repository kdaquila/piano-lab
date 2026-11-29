// The Blender model scripts' checks: ruff (formatting and lint) and mypy (types, against the
// fake-bpy-module stubs of Blender's Python API), run by uv in the scripts' own environment
// (docs/hardware/blender/.venv), exactly as docs/hardware/blender/uv.lock pins it. uv fetches
// Python itself. Blender isn't needed: it only runs the scripts.

import { join } from 'node:path';
import { exec, repoRoot, requirePrograms, stage } from '../lib/run.ts';

/** The scripts' folder: their pyproject.toml, uv.lock and the scripts. */
const root = join(repoRoot, 'docs', 'hardware', 'blender');

/** Runs a tool in the locked environment; fails the stage if it fails. */
function uv(args: readonly string[]): Promise<void> {
    requirePrograms(['uv'], process.env);
    return exec('uv', ['run', '--project', root, '--locked', ...args], {
        env: process.env,
        cwd: root,
    });
}

/** Formats the scripts with ruff: rewrites them when `write`, otherwise only checks them. */
export function format(write: boolean): Promise<void> {
    const name = write ? 'Format (ruff)' : 'Format check (ruff)';
    return stage(name, () => uv(['ruff', 'format', ...(write ? [] : ['--check']), '.']));
}

/** Lints the scripts with ruff. */
export function lint(): Promise<void> {
    return stage('Lint (ruff)', () => uv(['ruff', 'check', '.']));
}

/** Type-checks the scripts with mypy (strict) against the stubs of Blender's API. */
export function typecheck(): Promise<void> {
    return stage('Type check (mypy)', () => uv(['mypy']));
}
