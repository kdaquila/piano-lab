# Working agreements (every session)

- Work one plan step at a time, on its own branch with its own PR. Stop for the owner's review, and never merge without their go-ahead.
- Before handing a PR that changes code to the owner, run `/code-review` on it unprompted, after `npm run check` passes. Fix what it finds that's real, rerun the gate, and say in the handover what it found and what changed. Docs-only PRs don't need it.
- Discuss assumptions and open decisions before implementing, **one question at a time**, each with a recommendation.
- When a step changes a decision, update `docs/plan/` (and `docs/vision.md` if needed) in the same PR.
- Check facts about libraries and tools against current sources before stating them.
- Commits use the repo's git config (GitHub noreply email). Never commit secrets.
