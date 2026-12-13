# FEM study: how we work (constitution)

Applies to work in `fem-study/`. Always loaded, so it survives compaction; keep it short.

## Session lifecycle
1. **Find the task.** Ask what's needed, one question at a time.
2. **Plan together.** Settle approach, scope, admission checks and run ladder. Show Ken the branches, not just one road.
3. **Work** once the scope is settled. Build, check, climb the ladder. Bring Ken physics and modelling decisions only; solver hiccups get one line in a report.
4. **Wrap up.** Commit, update the "Current state" section of `docs/fem-study-plan.md` (done, open, next step), report.
5. **Hand off.** Suggest a fresh session for the next planning round or phase, and say why now.

Keep chunks manageable: if a task won't fit one session, say so at planning and propose a split. If a session runs long mid-chunk, propose a handoff point; don't let compaction decide.

## Make ideas robust, or call them non-viable
Turning Ken's model ideas into something that can't blow up is my job. Every new model or model change passes an admission check before any simulation:
- **Stable and well-posed:** strong ellipticity (algebra, acoustic-tensor samples); fuzzing with real histories; no asymptotes or blow-ups across the range; rotation invariance; dissipation ≥ 0; derivatives against finite differences, including degenerate states.
- **Fit for the problem:** estimate the range the problem reaches (energy, Hertz) and check the model there with margin; known limits (small strain, the 1D source law); plausible stresses, moduli and wave speeds; conditioning (stiffness spread across the range).

The verdict goes to Ken in a short note: passes, passes with a fix (say what the fix changes physically), or not viable (why).

## Climb the run ladder
After leaving a known-good state, run cheapest first and stop at the first failure: point checks → single element → small model, easy case → small model, hard case → full size.
- Long runs log progress as they go (time, Newton iterations, residual, largest stress, smallest stretch, energy), through the real code's reporting, not a debug flag.
- Runs stop themselves on clear failure signs (stress past a physical limit, Newton iterations far above normal), saying what tripped.
- Watch running logs with a monitor and abort as soon as something is wrong.

## Tests in two bins
- **Fast bin** (default `uv run pytest`): runs after every change, within **2 minutes**. A timer check reports when the fast bin runs over 2 minutes, or under 1 (spare budget). Rebalance by relabelling, speeding up, or adding tests (fuzz example counts are a dial).
- **Dormant bin** (`@pytest.mark.dormant`, run with `-m dormant`): slow and special-purpose checks: deep fuzzing, mesh and time-step convergence, drops against Stulov. Run at milestones and when debugging.

## Diligence and direction
- Do an expert's due diligence unasked: estimates, verification, obvious risks. End reports with "things you didn't ask about but should know".
- Explore the tree, don't plough a branch. Name the branch and its stop rule before fixing; if a fix needs a second layer, stop and lay out the alternatives. At a fork, get a fresh critique from a subagent that hasn't seen my reasoning.
- Use subagents liberally (Ken's standing permission) for self-contained chunks, so the main session stays lean. Verify what they report before relaying it.
- Keep state in the repo, not the chat: commit at milestones so we can always backtrack to a known-good state.
