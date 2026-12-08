# Coding style (FEM study, Python)

The FEM study (`fem-study/`) is the owner's hands-on lane of the offline finite-element work: we build it together, in small pieces, so the owner can learn from it and contribute to it.

**Purpose:** this code is written so the owner can read it, understand it and navigate it in VS Code, and take part in writing it. When a rule and convenience disagree, readability for the owner wins. When a case isn't covered below, choose whatever keeps the code easiest for the owner to follow.

## The rules

### 1. One function per file
- Each file holds **one function**, and the file is named after it: `inharmonicity.py` holds `def inharmonicity(...)`. Imports then read `from fem_study.theory.inharmonicity import inharmonicity`, and Ctrl+P on the function's name opens it.
- A helper function gets its own file too, in the same folder as the function that uses it.
- **Classes are rare.** Write one only when a package or another circumstance forces it, and then one class per file.
- **Dataclasses are plain data, not behaviour:** one per file, in a `types/` folder.
- **Constants are grouped by theme** in their own files (steel's properties together, one string's dimensions together), not one per file.
- **Folders group by topic** (`theory/`, `beam/`, `stepping/`, ...), so the tree reads as a table of contents.
- **Tests mirror the tree:** `tests/theory/test_inharmonicity.py` tests `theory/inharmonicity.py`.
- **One physical quantity, one function.** A simple equation's function is a one-line `return`. When an equation has an intermediate quantity worth a name (the wave speed inside f0, the bending stiffness inside B), that quantity becomes its own function and is passed in, rather than computed as a local variable.
- **Tests are exempt from this rule.** The rules exist so the owner can read the code, and the owner doesn't plan to read the tests, so a test file may hold several tests and their helpers.

### 2. Functions are 100 lines or fewer
- Counted from the `def` line to the function's last line, **not counting the docstring**, so documenting well never costs anything. Blank lines and comments count.
- A longer function is split into helper functions, each in its own file (rule 1).
- Enforced by the package's check, not just agreed on.

### 3. Every function has a docstring
- **Every function, with no exceptions:** helpers, wrappers and tests included.
- What to write:
  1. **One opening sentence** on what it does or returns, in plain words.
  2. **Units** for every physical input and output (m, N, Pa, Hz, s).
  3. **Array shapes**, when the annotation doesn't make them obvious.
  4. **The equation it implements**, written out, and **its source** (paper or book, with the equation number) for physics.
  5. **Anything surprising:** assumptions, valid ranges, what happens with bad input.
- **Dataclasses** get a docstring, plus a comment on each field whose meaning or units aren't obvious from its name.
- **Constants** get a comment saying what they are and where the value comes from.

### 4. A fully typed path
- **All our code is type-hinted:** parameters, returns, dataclass fields and constants.
- **Dynamic and weakly typed libraries are wrapped.** A call into SciPy, a JAX transformation (`jax.grad`, `jax.jit`), matplotlib and the like sits inside a small type-hinted wrapper function, so the rest of the code only ever sees our own types. There is always a path through the code that follows type hints 100%, even when it delegates to untyped code underneath.
- **Array shapes are written in the signature** with jaxtyping (`Float[Array, "nodes 3"]`) and checked at runtime with beartype. A static checker can't check shapes; it reads them as plain arrays.
- **Checked with Pyrefly.** Formatting and linting use ruff, as in the rest of the repo.

### 5. Plain data and pure functions
Carried over from the C++ [coding style](coding-style.md):
- **Data is frozen dataclasses** (`@dataclass(frozen=True)`), with public fields and no methods beyond what the dataclass generates.
- **Functions are pure** wherever possible: values in, a new value out, no hidden state.
- **Mutation only on purpose:** when a function fills an existing array for speed, its docstring says so.
- **Nothing clever:** plain `for` loops are fine; no home-made functional abstractions.

### 6. Naming
- Python's conventions: `snake_case` functions, variables and files; `PascalCase` dataclasses; `UPPER_CASE` constants.
- **Units go in names** where a value is physical and its unit isn't obvious: `length_m`, `tension_n`, `frequency_hz`.
- **Physics symbols may keep their textbook names** inside a function (`EI`, `kappa`, `omega`), with the docstring or a comment tying each to its equation. `E * A` reads better than `youngs_modulus * cross_section_area` once the equation is on screen.

### 7. Sources beside the physics
- Every modelling choice and formula cites its source (paper, book or URL) in the docstring or in a comment next to it.

## Example

`fem_study/theory/inharmonicity.py`:
```python
def inharmonicity(young_modulus_pa: float, diameter_m: float, tension_n: float, length_m: float) -> float:
    """The string's inharmonicity coefficient B: how much its stiffness stretches the partials.

    B = π³·E·d⁴ / (64·T·L²), for a plain round wire pinned at both ends.
    Partial n then sits at fₙ = n·f₀·√(1 + B·n²).
    Source: Fletcher, "Normal vibration frequencies of a stiff piano string", JASA 36(1), 1964.
    """
    return math.pi**3 * young_modulus_pa * diameter_m**4 / (64 * tension_n * length_m**2)
```
