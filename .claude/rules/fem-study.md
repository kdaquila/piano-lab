---
paths:
  - "fem-study/**"
  - "docs/fem-study-style.md"
---

# FEM study (Python)

- **Follow [docs/fem-study-style.md](../../docs/fem-study-style.md)**; read it before writing or changing code here. In short: one function per file, functions of 100 lines or fewer (docstring excluded), a docstring on every function, a fully type-hinted path with typed wrappers around dynamic libraries (Pyrefly, jaxtyping), frozen dataclasses and pure functions, sources cited beside the physics.
- **This is the owner's hands-on lane.** Build in small pieces, explain the physics and maths before the code, and check in with the owner before and after each piece. Never build ahead on your own.
- **Estimate before modelling.** Don't model physics that a simple estimate shows won't meaningfully affect the sound; lead with the estimate.
- Listening to its output is in scope here (unlike the reference model in [docs/plan/README.md](../../docs/plan/README.md), which is never listened to).
