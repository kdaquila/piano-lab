# Security policy

piano-lab listens for connections, so it's treated as something worth attacking. What it protects, from whom, and how, is in [docs/security.md](docs/security.md), its threat model.

## Reporting a vulnerability

Please report it privately, not in a public issue: on GitHub, open the repository's **Security** tab and choose **Report a vulnerability** ([direct link](https://github.com/kdaquila/piano-lab/security/advisories/new)).

Helpful to include: what an attacker could do, what they need (a website the user visits, a device on the same network, a file the user opens, ...), and the steps to reproduce it. You'll get an answer in the report, and credit in the advisory if you'd like it.

Most worth reporting: anything that could let someone run code on, or read or write files of, the computer piano-lab runs on, or drive piano-lab from somewhere [docs/security.md](docs/security.md) says shouldn't be able to.

## Supported versions

piano-lab is source-first and has no releases yet: fixes go to the `main` branch. To get one, update your checkout:

```
git pull
npm install
npm run build
```

## Hearing about fixes

piano-lab doesn't check for updates itself. Fixes that affect users are published as [GitHub security advisories](https://github.com/kdaquila/piano-lab/security/advisories). To be told about releases, use **Watch → Custom → Releases** on the repository's GitHub page; each release says which advisories it fixes.
