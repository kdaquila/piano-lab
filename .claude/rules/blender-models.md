---
paths:
  - "docs/hardware/blender/**"
  - "scripts/blender/**"
---

# The Blender cabinet models

Full guide: [docs/hardware/README.md](../../docs/hardware/README.md), *The Blender models*.

- **The script is the source of truth.** A `.blend` the owner sends is a proposal: run `npm run blender -- <model> <file.blend> --inspect`, read what changed, and fold it into the script as parameters or new parts. Never commit a `.blend`.
- **Only Blender features whose result is known from the text:** meshes with their vertices and faces written out (the `kit.py` shapes), empties as hinges, collections, Principled BSDF materials, named cameras, custom properties. No modifiers, Geometry Nodes, constraints or drivers.
- **Model coordinates:** write parts in the three.js axes (x across, y up, z towards the player, metres) and let `kit.bv` convert. Rotate hinges with `kit.set_rotation`.
- **Object names are unique and stable:** `--inspect` matches parts by name. A hinge empty is `<part> hinge`.
- **Check by rendering, not by reading:** `--report` for the checks, `--render out.png --view <camera>` (with `--state` and `--set`) to look, before handing over.
- **Typed:** every function is annotated (mypy strict, against the fake-bpy-module stubs). `npm run check:blender` runs ruff and mypy without Blender; `npm run format:blender` formats. Don't silence a stub error without a comment saying why the stubs are wrong there.
