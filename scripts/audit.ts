// audit: checks piano-lab's dependencies for known security advisories (docs/security.md, T22).
//
// - npm packages: `npm audit`, against the GitHub Advisory Database. (GitHub's Dependabot also
//   watches these and opens a PR for each fix.)
// - C++ dependencies: GitHub can't read cmake/Dependencies.cmake, so each pinned release is looked
//   up in the OSV database (https://osv.dev) by its repository and tag. OSV knows many C++
//   projects through their Git history, but not all, and not code a project bundles inside itself
//   (e.g. JUCE's copies of zlib and libpng): "none known" isn't proof of none.
//
// Run it at the start of each plan step and before each release. It needs the network.

import { readFileSync } from 'node:fs';
import { join } from 'node:path';
import { styleText } from 'node:util';
import { noArgs, repoRoot, run, runTask, stage, TaskError } from './lib/run.ts';

/** A C++ dependency as pinned in cmake/Dependencies.cmake. */
interface Pinned {
    name: string;
    /** The repository's URL, e.g. https://github.com/gabime/spdlog */
    repository: string;
    /** The Git tag the release was downloaded from, e.g. v1.17.0 */
    tag: string;
}

/** Reads every CPMAddPackage with a GitHub release URL from cmake/Dependencies.cmake. */
function pinnedDependencies(text: string): Pinned[] {
    const pinned: Pinned[] = [];
    for (const [, block] of text.matchAll(/CPMAddPackage\(([\s\S]*?)\n\s*\)/g)) {
        const name = /NAME\s+(\S+)/.exec(block ?? '')?.[1];
        const url = /URL\s+(\S+)/.exec(block ?? '')?.[1];
        // github.com/<owner>/<repo>/archive/refs/tags/<tag>.tar.gz, or
        // codeload.github.com/<owner>/<repo>/legacy.tar.gz/refs/tags/<tag>
        const match = url
            ? /^https:\/\/(?:codeload\.)?github\.com\/([^/]+)\/([^/]+)\/.*refs\/tags\/(.+?)(?:\.tar\.gz|\.zip)?$/.exec(
                  url,
              )
            : null;
        if (name === undefined || match === null) {
            throw new TaskError(
                `Can't tell the repository and tag of ${name ?? 'a dependency'} in cmake/Dependencies.cmake (${url}).`,
            );
        }
        const [, owner, repo, tag] = match;
        pinned.push({ name, repository: `https://github.com/${owner}/${repo}`, tag: tag ?? '' });
    }
    return pinned;
}

/** One advisory OSV knows of. */
interface Advisory {
    id: string;
    summary?: string;
    aliases?: string[];
}

/** The advisories OSV knows of for a dependency's release. */
async function advisories(dependency: Pinned): Promise<Advisory[]> {
    const response = await fetch('https://api.osv.dev/v1/query', {
        method: 'POST',
        headers: { 'content-type': 'application/json' },
        body: JSON.stringify({
            version: dependency.tag,
            package: { name: dependency.repository, ecosystem: 'GIT' },
        }),
        signal: AbortSignal.timeout(30_000),
    });
    if (!response.ok) {
        throw new TaskError(`OSV answered ${response.status} for ${dependency.name}.`);
    }
    const body = (await response.json()) as { vulns?: Advisory[] };
    return body.vulns ?? [];
}

/** Looks up every pinned C++ dependency, and throws if any has an advisory. */
async function auditCpp(): Promise<void> {
    const text = readFileSync(join(repoRoot, 'cmake', 'Dependencies.cmake'), 'utf8');
    let found = 0;
    for (const dependency of pinnedDependencies(text)) {
        const known = await advisories(dependency);
        const label = `${dependency.name} ${dependency.tag}`;
        if (known.length === 0) {
            console.log(`${styleText('green', 'none known')}  ${label}`);
            continue;
        }
        found += known.length;
        console.log(styleText('red', `${known.length} known  ${label}`));
        for (const advisory of known) {
            const aliases = advisory.aliases?.length ? ` (${advisory.aliases.join(', ')})` : '';
            console.log(`    ${advisory.id}${aliases}: ${advisory.summary ?? ''}`);
            console.log(`    https://osv.dev/vulnerability/${advisory.id}`);
        }
    }
    if (found > 0) {
        throw new TaskError(
            `${found} advisories for the C++ dependencies. Upgrade them in cmake/Dependencies.cmake ` +
                '(the version and the SHA-256 together), or note in docs/security.md why one ' +
                "doesn't affect piano-lab.",
        );
    }
}

/** Runs `npm audit` for every workspace, and throws if it finds anything. */
async function auditNpm(): Promise<void> {
    const npm = process.env['npm_execpath'];
    if (npm === undefined) {
        throw new TaskError('Run this through npm: npm run audit');
    }
    const code = await run(
        process.execPath,
        [npm, 'audit', '--workspaces', '--include-workspace-root'],
        {
            env: process.env,
        },
    );
    if (code !== 0) {
        throw new TaskError(
            'npm audit found advisories, or failed to check (e.g. no network): see its output above. ' +
                'For advisories, `npm audit fix` may fix them.',
        );
    }
}

await runTask(async (args) => {
    noArgs(args);
    await stage('npm packages (npm audit)', auditNpm);
    await stage('C++ dependencies (OSV)', auditCpp);
});
