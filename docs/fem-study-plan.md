# FEM study: plan

The FEM study (`fem-study/`) is the owner's hands-on lane of the offline finite-element work: a slow, high-accuracy simulation of piano strings, built together so the owner learns from it and shapes it. Its code follows [fem-study-style.md](fem-study-style.md). This file holds its goals, the decisions taken so far and why, and what we expect to learn.

## Two lanes of offline FEM work
- **The reference model** ([plan](plan/README.md), after the MVP) checks piano-lab's real-time engine. It's a baseline, never a sound to listen to.
- **This study** is the interactive lane. It aims as close to ground truth as is practical, and **listening is in scope**: one of its goals is to hear which modelling choices are audible through the signal chain. What it teaches may later feed the reference model or the engine; it isn't bound by the reference model's constraints (library, run time, the owner's machine).

## How we work
- **Top-down.** We talk through the whole solution first; the owner chooses where to drill into the derivations. Textbook derivations aren't walked step by step unless the owner asks.
- **Estimate before modelling.** Physics a simple estimate shows to have no meaningful effect is left out, with the estimate recorded. "Meaningful" includes indirect effects: a detail too small to hear directly can still break a symmetry and seed hard-to-predict behaviour, such as the splitting and coupling of the two polarisations. So an effect is compared against the scale of what it feeds (mode splittings of hundredths of a hertz), not only against pitch thresholds.
- **Include rather than simplify.** Simplifying a simulation can deviate from reality in unexpected ways (frictionless contact once detuned the horizontal polarisation by about 7 cents), so the first version includes as much real physics as we can, balanced against run time and complexity. Pieces can still be switched off in comparison runs, as experiments rather than as simplifications.
- **The owner makes the model and product decisions**; implementation details are the agent's, explained when they matter.
- **Never build ahead.** Each piece is proposed, built, shown, and checked in on.

## Milestone 1: middle C, struck
A single middle C string (C4), struck by its hammer, gently and hard, so its nonlinear effects show: pitch glide, phantom partials, both polarisations.

**Scope (2026-12-09):** the string, its supports, and its hammer, with gravity, air resistance, the steel's internal damping and friction at every contact from the start. The supports are rigid: no bridge or soundboard motion yet, so losses into them are still missing. Decay is partly a result (air, steel, friction), no longer a fade we choose.

**Geometry sources:** the owner is building a digital scale model of a grand piano's cross-section from published measurements, which will supply the plate, agraffe, tuning-pin, bridge and soundboard positions.

**String data:** Chabassier and Duruflé, INRIA RT-0425 (2012), appendix A, column C4: speaking length 0.657 m, diameter 1.006 mm, tension 741 N, steel E = 2.02e11 Pa, G = 8e10 Pa, ρ = 7850 kg/m³. Derived: f0 = 262.26 Hz, B = 3.13e-4, first longitudinal mode 3.86 kHz (`fem_study/theory/`).

**Steps, each checked in on with the owner:**
1. **Mesh and speed benchmark.** The wire meshed as a straight, slack cylinder; timing explicit and implicit time stepping on coarse meshes to measure the cost per second of sound, and 32-bit against 64-bit precision.
2. **Stringing.** The tuning pin's clamp draws the wire in, in small steps, each a static solve, pulling the slack wire up to tension against its supports. With friction the strung state depends on that history, as in a real piano. The bends at the agraffe and the bridge come out of contact, not out of the mesh.
3. **Modes.** The tuned string's linear modes. First with idealised supports (sharp edges, no back lengths), which must converge to the stiff-string formula; then with the realistic geometry, measuring what changes.
4. **Strikes.** Gentle and hard hammer strikes stepped in time, recording what's listed below.
5. **Analysis.** The views and checks below, and the hypotheses tested.

## Model decisions

| Date | Decision | Why |
|---|---|---|
| 2026-12-08 | Started as a geometrically exact beam (Simo–Reissner) | a rod with rigid cross-sections; estimates showed the cross-section's own deformation is inaudible for wire |
| 2026-12-09 | Beam became a Kirchhoff rod (no shear) | shear moves partial 30 by about 1 cent at 8.9 kHz, and the stiff-string formula we check against is the no-shear result |
| 2026-12-09 | **Rod replaced by a 3D elastic solid** | fewest assumptions, as close to ground truth as practical; no rotation or director machinery to derive; the slow lane can afford it, and it becomes the reference other models are judged against |
| 2026-12-09 | **Our own solver**, not an existing FEM package | a package hides the same choices (element, prestress, time integrator) and its default integrators damp or detune high partials; correctness rests on independent checks instead |
| 2026-12-09 | **Realistic supports** | the wire continues past the agraffe and the bridge to the tuning and hitch pins, pressing on rigid shapes (agraffe edge, bridge top, bridge pins) with contact. Pinned or clamped ends are only used as idealised geometry in the same code, to check against the formula |
| 2026-12-09 | **The agraffe becomes an elastic brass solid**, meshed like the wire: only its head (the block with the holes), held where it meets the collar; the collar and threaded shank are left out | brass is about half as stiff as the steel, and its give differs by direction (pressing, sliding, the thin walls between holes). That difference sets the polarisations' splitting, so it matters even though its direct effect on pitch is about 0.2 cents. A contact law alone would capture only the pressing direction |
| 2026-12-09 | **Middle C's wire goes through the agraffe's middle hole first**; an outer hole later, as a comparison | the middle hole is the cleanest baseline (brass on both sides); an outer hole adds a one-sided wall and probably a bigger sideways fan, a deliberate test of how much those asymmetries change the polarisations |
| 2026-12-09 | **The wire bears on the top of the agraffe hole** | the hammer strikes upward, driving the string into its bearing rather than off it (PTG forum discussion; old agraffe patents). The first stringing code had it on the bottom |
| 2026-12-09 | **Stringing by a static Newton solve with a banded direct solve**, replacing dynamic relaxation | settling by time stepping takes hours and its slowest parts barely converge (see Stringing below). The wire is long and thin and numbered slice by slice, so its stiffness matrix is banded (about 509 wide out of 235,000) and can be factorised directly in about a minute. The same matrix serves the modes step |
| 2026-12-09 | **Include more real physics from the start: gravity, air resistance, the steel's internal damping, friction at every contact, and the hammer** | simplifications can deviate from reality in unexpected ways; the first version should be as realistic as run time and complexity allow (see How we work) |
| 2026-12-09 | **Gravity** on the wire and the hammer | negligible next to 741 N, but it breaks the up-down symmetry and loads the supports one way; it drives the hammer's fall after the strike |
| 2026-12-09 | **Air resistance** on the wire's surface, from its velocity | a main damping source for the low partials; the formula (Stokes's oscillating cylinder, as adapted by string-damping papers such as Valette's) is to be confirmed |
| 2026-12-09 | **The steel's internal damping as a loss factor**, built from a few relaxation terms (a generalised Maxwell or Zener model) tuned to a near-constant loss over the audio band | a damping force proportional to strain rate (Kelvin–Voigt) would damp the 25 MHz numerical mode hardest and shrink the explicit time step; relaxation terms don't. η for piano wire is to be found (of order 1e-4) |
| 2026-12-09 | **Nothing frictionless:** every contact gets a material pair and a Coulomb friction coefficient, by a regularised stick–slip law that remembers each contact node's stick point | frictionless contact detuned the horizontal polarisation; and friction makes the strung state depend on how the wire was tensioned (hypothesis 2), so stringing becomes a loading history |
| 2026-12-09 | **The hammer replaces the pluck:** felt, head and shank, starting in free flight just before contact | the jack escapes before the strike, so free flight with a measured velocity is the real starting state, not an artificial push. Felt is nonlinear and hysteretic (Stulov's model is the usual reference); the shank flexes on its flange's pivot. How finely to model each is open until the owner's research. Middle C has three strings under one hammer, so how much hammer one string gets is also open |
| 2026-12-09 | **Support geometry and materials wait for the owner's research**; work that doesn't depend on them (the static solver) goes ahead | Igrec's "Pianos Inside Out" (2013) covered only part of it; the owner is piecing the rest together from several sources and the scale model |
| 2026-12-11 | **Every part the string touches becomes an elastic FEM body**, together with a block of what holds it (a bridge pin with bridge maple around it, the agraffe head in the plate), fixed at the block's far faces. This replaces the rigid shapes of "Realistic supports" and widens the agraffe decision to all supports. Where two meshes touch, a Hertz spring from the two materials fills in the contact patch the meshes can't resolve (about 60 µm across). A part far above the audio band may be reduced in advance to its contact stiffness, once a test shows that matches its full mesh | the string is what we model, so what it touches should be modelled accurately too. An estimate for a bridge pin (6 mm free length and 50 N side force, both assumed) gives its bending stiffness as about 5e6 N/m, softer than the contact patch's Hertz stiffness (about 1.4e7 N/m), and the wood around it is probably softer still. Rigid shapes with Hertz springs would keep the smallest give and leave out the largest. The pin's first bending mode, about 48 kHz, is above audio, so it acts as a spring, not a resonator. Until the soundboard is modelled, the bridge's fixed base stands in for its motion |
| 2026-12-11 | **The three felts are meshed FEM bodies:** the hammer felt, the understring felt and the rear felt. They share one felt material law, nonlinear and lossy, calibrated so that a meshed hammer reproduces published measurements of hammer force against compression. Felt stress–strain data, if any is found, comes first | a lumped law (Stulov's) gives only the total force, so how it spreads along the string would have to be assumed. That spread filters the high partials, which is much of the difference between soft and hard blows. The felt is 9.5 mm thick and compresses by about a millimetre, which a mesh handles comfortably |
| 2026-12-11 | **The hammer's head and shank are meshed as orthotropic maple**, joined to a fixed flange by a hinge at the centre pin with friction torque. The flange itself is not meshed | the shank flexes during the 1–4 ms contact and changes how the felt meets the string. Wood is much stiffer along the grain (about 10 GPa) than across it (under 1 GPa). The flange is off the string's path and much stiffer than the shank. Maple's constants come from wood handbooks; the centre-pin friction comes from technicians' published torques |
| 2026-12-11 | **Milestone 1 strikes one string with the whole hammer, centred on it.** All three unison strings follow soon after | a whole hammer on one string is a real physical system, and cheaper for the first test. It carries about three strings' worth of hammer, so the blow is heavier and the contact longer than middle C's normal strike: results are read with that in mind. It is close to the historical una corda (a modern grand's soft pedal strikes two strings) and needs no unison spacing |
| 2026-12-11 | **The hammer's hinge is meshed as real parts**, superseding "the flange itself is not meshed" above. They are: the flange's two cheeks (maple, fixed where the flange is screwed to the rail), the centre pin (about 1.3 mm, steel or nickel silver), and the wool cloth bushings (the felt law, with values fitted or tested for sensitivity). The shank's hub meets them through contact with friction | the hammer is in free flight at the strike, so the joint is its only "grip". The bushing friction is tiny next to the strike: technicians set 2–5 g at 23 mm, about 0.5–1 mN·m, against several N·m from the felt force. The cloth's give, though, lets the hub shift under load, and that may change how the hammer's momentum reaches the string. The bushing cloth is uncertain, so the strike is run at a couple of bushing stiffnesses |
| 2026-12-11 | **The first hammer is new and unvoiced, at ordinary room humidity**: the felt is calibrated directly to Stulov's middle C fit (key 40 of his Abel set). Voiced or humid hammers come later, as variations | it's the only state with measured middle C data, so the calibration target needs no guessed adjustment. Humidity can soften the felt more than threefold and voicing softens it for good, so each is a separate test. A voiced hammer, as in a concert grand, is the natural second test |
| 2026-12-11 | **The string model waits for open-grand-piano's milestone 3 (the 3D layout)** rather than being built in-plane from step 1.2c first. Work that doesn't depend on the layout can go ahead | side bearing turns the bridge pins into real sideways supports, which feeds the polarisation splitting, one of the main questions. An in-plane model would leave that out, and filling the gap with FEM-side angles would break the rule that geometry comes from the reference model |
| 2026-12-11 | **The wire's two ends are clamped, not wrapped.** Each passes through a hole in its meshed pin (the tuning pin in a pinblock block, the hitch pin in a plate block) and is held there as if by a set screw: the end's nodes are tied to the hole's surface. Stringing draws the tuning pin's clamp back along the wire, like a turnbuckle, instead of turning the pin. At the hitch end the real string ends in an eye round its own pin (open-grand-piano's choice), so the clamp there stands in for a loop that shares no wire with another string | a three-turn coil or a 180° wrap is almost a separate simulation (wire on a shaft) and would need a much finer mesh. A clamped end is a valid way to mount a string. Friction around a wrap multiplies quickly (the capstan effect), so a real wrap almost certainly doesn't slip during a note either. Stringing still builds up history through friction at the agraffe and the bridge. The wraps can be checked later by modelling one in full |

### The 3D model
- **Material:** St Venant–Kirchhoff (Hooke's law with exact geometry); strains stay under 1%.
- **Mesh:** 27-node quadratic bricks (positive lumped masses, unlike the 20-node kind) on an O-grid cross-section, about 12 elements per slice; about 0.2 mm long near contacts and 1–2 mm elsewhere, graded smoothly. Generated by our own code. The supports are exact rigid shapes, not meshed, except the agraffe's head, which becomes a meshed brass solid (decisions above).
- **Energy in, forces out:** the stored energy is written as a function; JAX differentiates it for the forces and stiffness.
- **Time stepping:** explicit central differences (velocity Verlet). The benchmark (2026-12-09, owner's CPU, `fem_study/runs/benchmark_stepping.py`) measured it against implicit Newmark:
  - **Explicit:** the step is about 1e-8 s, 100 million steps per second of sound, set by a 25.6 MHz mode inside the cross-section's core, the same along the whole wire. So local time stepping would save only about 5%, and a bigger core only moves the limit into the ring. The one cross-section lever left is fewer, larger elements, to be judged by the convergence tests in the modes step.
  - **Implicit** steps 130 times longer but needs about 2,200 conjugate-gradient iterations per step with a diagonal preconditioner: about 30 times slower overall. Only a much better preconditioner (multigrid) could change that.
  - **Implicit with a stored banded factor** (2026-12-10, `fem_study/runs/benchmark_banded_implicit.py`, the full straight wire plucked, 64-bit): the static solver's banded Cholesky replaces conjugate gradients. Factorising 4M/Δt² + K takes 9 s; each solve with the factor 0.21 s; reusing one factor across steps (modified Newton) takes 3–4 solves per 1.3 µs step, 1.0 s per step in all: **about 9 days per second of sound**, against 58 for explicit in 64-bit, the precision the strung state needs. Not yet counted: refactorising when contact or friction changes, and the speed-ups still open (a better first guess, a looser tolerance, a 32-bit factor with 64-bit residuals).
  - **Mixed precision:** the state is kept as displacements in 64-bit and the forces are worked out in 32-bit, which halves the cost and tracks the all-64-bit run to a few parts per million. Pure 32-bit fails: absolute positions round away the motion of a step.
  - **Mixed precision fails from the strung state as built:** stringing found that once the displacements are millimetres (the far end moves about 4 mm), rounding them to 32-bit adds strain noise of about 1e-6. That acts as a small random force, and fast vibrations that are barely damped soak it up and grow like a random walk. Before the plucks, displacements will be measured from the strung state, so the 32-bit arithmetic only sees the micrometre-sized pluck motion.
  - **Cost:** about 30 days per second of sound on the owner's CPU in mixed precision (58 in 64-bit).
- **Stringing** (`fem_study/stringing/`, `fem_study/runs/string_middle_c.py`):
  - **Supports** are exact rigid shapes: the agraffe's hole with rounded edges, the bridge top as a bar with rounded front and back edges, two upright bridge pins. They're placed so the strung path bends 2° at the agraffe (placeholder), 8° sideways at each bridge pin (side bearing) and 1° down leaving the bridge (downbearing), with the speaking length level at 0.657 m. The back lengths are 50 mm and 120 mm (placeholders).
  - **Contact** is a frictionless penalty energy, ½·k·A·d² for a surface node of area share A sunk d into a support, with k = E/r. JAX differentiates it like the steel's energy. Friction comes later, if the modes or plucks show it matters.
  - **Settling**, as first built, is dynamic relaxation: the real explicit stepper with a drag on every node, which critically damps the slowest motion settling needs, the speaking length's sideways fundamental (c = 2·2π·262 Hz). It keeps the real masses, and the drag comes from the physics, not a setting. Every mode then decays at least e-fold per 70,000 steps, so settling takes hours on the owner's CPU. Two cheaper versions failed:
    - Kinetic damping (zeroing every velocity at each kinetic-energy peak) stalled at 0.2 N: the wire's fast inner vibrations set the peaks, so the slow sliding around the supports kept restarting from rest.
    - A drag tuned to the slowest stretching mode overdamped the sideways shapes, which then crept.

    It starts from the wire laid along the bent path, each bend rounded over 7 mm (2·√(EI/T)) and stretched to the tension the St Venant–Kirchhoff steel needs, ε = 0.4584% for 741 N. The tuning pin is the knob: after each settle, the tuning-pin end is pulled along the wire by ΔT·L/(EA), and the wire settles again until it carries 741 N within 0.2 N.
  - **What settling showed:**
    - It needs 64-bit forces (the mixed-precision finding above).
    - Pulling only the tuning pin's end struck the wire with a ±50 N stretching wave. The pull is now shared along the wire, as a slow turn would be, and after a start or a turn a heavier drag first critically damps the stretching waves (c = 2π·√(E/ρ)/L, for about 42,000 steps).
    - After 4 hours the speaking length was within 0.6 N of 741 N and the sideways imbalance near the bridge had fallen from ±11 N to about 1 N. But the run behind the bridge still carried about 2 N more than the speaking length and was closing only slowly, about 12 more hours at that rate. A frictionless support can't hold a tension difference, so the wire wasn't at rest yet.
    - That led to the static Newton solve (decisions above). The dynamic relaxation code stays as an independent check: settled and solved answers should agree.
  - **Frictionless contact in a loose hole is unphysical sideways:** with the placeholder hole (1.2 mm for a 1.006 mm wire), nothing but the hole's curvature centres the wire sideways, a spring about 40 times softer than vertically. That would detune the horizontal polarisation by about 7 cents. Real static friction (about 0.3 × the bearing load) probably holds the wire, so friction at the agraffe is needed before the modes, not later.
- **Computing:** short clips and coarse meshes on the owner's PC; long runs on a cloud GPU (JAX's GPU support needs Linux). Mixed precision makes consumer-class GPUs usable, since only the force arithmetic is 32-bit.
- **Watch for:** bending locking (checked by convergence to the stiff-string formula), and aliasing when the output is thinned to audio rate (filtered first).

### Support geometry
**From open-grand-piano, step 1.2c (PR 4).** These supersede the placeholders below wherever they overlap; sources are in that repo's docs/research/c4-shopping-list.md.
- **Agraffe:**
  - The counter-bearing is 7 mm above the plate, level with the hole, so the wire turns 1.48° down onto the hole's **top**, about 19.2 N at 741 N.
  - The hole is 1.4 mm across (a design; a 1.40 mm cleaning cord is sold), countersunk at 90° to 2.0 mm on both faces, and 10.5 mm long along the string (an estimate).
  - The hole's axis is at −0.74°, halfway between the wire's two directions, so the wire bears at the hole's middle and clears both faces.
  - The speaking length starts at that bearing point.
- **Speaking length:** from the agraffe bearing point to the front bridge pin's centre line, horizontally. Along the string it's about 0.2 mm longer.
- **Wire:** 1.006 mm (RT-425).
- **Pins:**
  - Bridge pins are No. 8 (2.44 mm), 25 mm long, 4 mm above the cap and 21 mm deep. They lean 7.5° in the section.
  - In plan, bridge pins lean 20–30° sideways and 5–10° away from the bridge (Igrec p. 477).
  - The hitch pin stands 4.5 mm above the plate (an estimate).
  - The tuning pin stands 20 mm above the plate (an estimate), with the coil 5 mm up.
- **Bridge-pin estimate revisited:** with 4 mm above the cap instead of the assumed 6 mm, the pin's bending stiffness rises about (6/4)³ ≈ 3.4 times, to about 1.7e7 N/m. That's comparable to the Hertz stiffness rather than softer than it, and the first bending mode rises to roughly 100 kHz. The wood around the pin is still unestimated. Meshing the pin with its wood stands.
- **Hammer:**
  - Head 9.5 mm thick, 54 mm long and 12.7 mm wide; felt 9.5 mm thick, cut 42 mm long; crown radius 14.2 mm.
  - With soft maple at 0.60 g/cm³ and felt at 1.0 g/cm³, that gives 8.9 g. It agrees with Stulov's 8.27 g and RT-425's 8.71 g. Igrec's 7.3 g is a strike weight, not a head mass.
- **Middle C's stringing:**
  - Every string is tied to its own hitch pin by an eye in the wire's end, the Bösendorfer and Grotrian way (Igrec p. 224). This is the owner's decision; Steinway double-strings instead.
  - Middle C's three strings share no wire with each other or with a neighbour.
  - Each has the same hitch-pin contact and the same overall length.
- **Waiting for OGP milestone 3:**
  - side bearing, the fan, plan positions, the unison's spacing, and the hammer's sideways position.
- **Waiting for OGP milestone 2:**
  - the flange and centre pin.

**Earlier placeholders.** No source gives one piano's middle C hardware, so typical published values are used, labelled as such:

| Quantity | Value | Source |
|---|---|---|
| Downbearing at the bridge | about 1° (0.5–1.5° across the scale) | construction texts and technicians |
| Side bearing at the bridge pins | about 7–10° | technician sources |
| Bridge pin diameter | about 1.85–2.15 mm | pin size tables |
| Speaking length starts | about 1.5 mm inside the agraffe | technician guidance |

**The agraffe head**, measured from an owner's photo of a three-hole agraffe beside a ruler (about ±0.3 mm):

| Quantity | Value |
|---|---|
| Head width, across the holes | about 8.1 mm |
| Head height, top to collar | about 6 mm |
| Hole spacing, centre to centre | about 3.0 mm |
| Hole centres below the top | about 3.6 mm |
| Hole opening on the face | about 1.4 mm, funnelled (countersunk) to about 2 mm |
| Collar diameter | about 8.3 mm |
| Depth along the string | not seen; 5 mm placeholder |
| Bore behind the funnel; funnel on the back face | not seen |

Brass: E about 97–125 GPa, ν about 0.31–0.37, ρ about 8,500 kg/m³ (handbook ranges; the alloy isn't known).

**Open, waiting for "Pianos Inside Out":**
- **The front length's direction:** how steeply it comes down from the tuning-pin coil onto the agraffe, and how far it fans sideways (photos of grands show clear fans). Placeholders if nothing is found: 5° down and 4° sideways, giving about 65 N down and 50 N sideways on the agraffe.
- **A counterbearing:** the book describes a front duplex segment in grands, from the agraffe to a counterbearing, which may add a support between the agraffe and the tuning pin.
- **The understring felt** woven through the front lengths to mute them: a soft, lossy contact.
- **Friction** at the agraffe and the bridge pins.
- The bridge's edges, and the back lengths to the tuning and hitch pins (50 mm and 120 mm placeholders).

Each placeholder gets a sensitivity test; only values the polarisations or the sound turn out to depend on get a closer search (Conklin's papers, scale-design texts).

### Felt data
**The law.** Stulov's hereditary law, written for felt as a material (Kartofelev & Stulov, Acta Mech. 225, 3103–3113, 2014):

σ(t) = E_d [ε^p(t) − (γ/τ₀) ∫ ε^p(ξ) e^((ξ−t)/τ₀) dξ], for compression only (ε ≥ 0).

- Under fast loading it is E_d·ε^p; under slow loading E_s·ε^p, with E_s = (1−γ)·E_d.
- The kernel is printed as "γτ₀"; only γ/τ₀ makes the units work.
- It is a nonlinear relaxation term, the same mechanism as the steel's internal damping.

**Material values:**

| Source | Material | E_s (static) | γ | τ₀ | E_d (fast) | ρ |
|---|---|---|---|---|---|---|
| Kartofelev & Stulov 2014 | pads of hammer felt | 0.6 MPa, measured | 0.99, chosen | 20 µs, chosen | 60 MPa | 10³ kg/m³, measured |
| Stulov, Vienna Talk 2015 | felt pads | 0.06 MPa measured (0.05 used) | 0.99, chosen | 14 µs, chosen | 5 MPa | 10³ kg/m³ |

- The two static moduli differ tenfold, and neither paper explains why.
- p = 1.5 appears only in illustrative wave examples.
- Neither paper gives sideways behaviour (Poisson's ratio), tension behaviour, anisotropy, or the pre-stress of felt glued onto the molding.

**Whole-hammer values** (Stulov, Acta Acust. 91, 1086–1097, 2005). A fit across a set of unvoiced Abel hammers, from drop tests onto a rigid face:
- F = F₀[u^p − (ε/τ₀) ∫ …], with F₀ in N/mm^p.
- At key N = 40 (middle C) the set's fit gives:
  - p = 4.30, ε = 0.9929, τ₀ = 2.06 µs, F₀ = 15,500·e^(0.059·40) ≈ 1.64e5 N/mm^p;
  - hammer mass m₀ = 8.27 g.
- Other findings:
  - String dummies of 1, 2 and 5 mm gave the same curve as the flat face.
  - Humidity from 0% to 100% cut F₀ from 16.0 to 4.7 kN/mm^p, with τ₀ rising from 2.7 to 3.1 µs.
  - Voicing softens a hammer for good.
  - Hammers from different makers were similar.

**Calibration plan.**
- Fit the material law's E_d, p, γ and τ₀ so that a meshed middle C hammer, dropped on a rigid face as in Stulov's device, reproduces the N = 40 whole-hammer curve.
- The whole-hammer p (about 4.3) is larger than a material p because the contact area grows as the crown flattens. The mesh supplies that growth.
- Still to find: felt's sideways behaviour and tension stiffness. Wool felt in tension starts at roughly 10 MPa (Textile Research Journal, doi 10.1177/0040517520915836), far above its static compression modulus.
- Supporting data: Masoudi & McPhee (Multibody Syst. Dyn., doi 10.1007/s11044-015-9483-6) plot quasi-static loading and unloading of hammer felt (Stamm's thesis), reaching about 3e5 Pa at about 14% strain.

### Hammer and action data
**Soft (red) maple, at about 12% moisture**, the hammer wood open-grand-piano uses (USDA Wood Handbook, FPL-GTR-190, 2010, chapter 5):
- From Table 5–3a:
  - specific gravity 0.54 (oven-dry weight, volume at 12%), so a density of about 600 kg/m³;
  - bending modulus 11.3 GPa.
- E_L is about 1.1 × 11.3 = 12.4 GPa, as Table 5–1's note advises.
- Elastic ratios from Table 5–1:

| Quantity | Ratio to E_L | Value |
|---|---|---|
| E_T | 0.067 | 0.83 GPa |
| E_R | 0.140 | 1.74 GPa |
| G_LR | 0.133 | 1.65 GPa |
| G_LT | 0.074 | 0.92 GPa |
| G_RT | not given (nor for sugar maple) | still to find |

- Poisson's ratios from Table 5–2:
  - μLR 0.434, μLT 0.509, μRT 0.762, μTR 0.354, μRL 0.063, μTL 0.044;
  - the table's column order is LR, LT, RT, TR, RL, TL.
- Sugar (hard) maple, as an alternative: specific gravity 0.63, E_L about 13.9 GPa, ratios 0.065, 0.132, 0.111, 0.063, and Poisson's ratios 0.424, 0.476, 0.774, 0.349, 0.065, 0.037.
- Which way the grain runs in the shank and the molding is still to find.

**Strike velocities.** Askenfelt & Jansson (JASA 90, 2383–2393, 1991), as cited by Goebl (JASA 2001):
- the hammer's final velocity is about 1 m/s for piano and about 5 m/s for forte;
- key travel takes 160 ms and 25 ms respectively.
- Goebl's Bösendorfer measurements of melody notes were around 1.0–1.3 m/s.
- The pp and ff extremes need the 1991 paper itself.
- Askenfelt & Jansson's KTH lecture "The motions of the key and the hammer" (speech.kth.se/music/5_lectures/askenflt/motions.html) adds:
  - a forte C4 hammer reaches about 5 m/s, near the fastest they observed;
  - key velocities are 0.3–0.5 m/s at mezzo forte and seldom above 1 m/s in forte;
  - the hammer travels about five times as far as the key.
- **Velocities at p, mf and f for C4:** Sato & Samejima (Acoust. Sci. & Tech. 44(3), 2023, Fig. 5) reprint Askenfelt & Jansson 1991's Fig. 3.
  - Read by eye from that reprint, the final hammer velocities are about 1 m/s at p, about 2 m/s at mf and about 5 m/s at f.
  - The hammer's travel to the string is about 48 mm, which agrees with OGP's 47 mm blow distance.
  - pp and ff are still not covered.
- **Sato & Samejima also strike one C4 string with a whole hammer** (8.71 g, from RT-425), as we chose. They give two reasons: it's a first stage, and they want the shank's motion as it really is.
  - Their table gives a 0.126 m shank (Yamaha C7X, measured) and a wood density of 720 kg/m³.
  - It also gives the shank's modulus as 1.0e11 Pa, which can't be maple and is probably a typo.
- **A check for the meshed hammer:** the lecture reports the hammer vibrating on its flexible shank in two motions. One is a slow "backwash" at about 50 Hz, stronger with gentle touch. The other is a "ripple" at about 400 Hz, typical of vigorous touch. These come from a mezzo forte B3, measured while the hammer is still driven by the action. Our free hammer on its meshed hinge should show a shank mode near 400 Hz. The 50 Hz motion probably involves the key and the action, which we don't model.

## What a run records
- **At audio rate (48 kHz):** the forces on each support; kinetic, strain and total energy; tension (the speaking length's average and about 6 cuts, including the back lengths); a few probe points; the amplitude of each linear mode. About a gigabyte per second of sound at most. Each signal is low-pass filtered before it's thinned to audio rate.
- **Full-wire snapshots:** a few hundred, for animation and debugging, plus a rolling buffer of recent states that's saved when a watchdog fires (energy appearing from nothing, NaN, a contact force dropping to zero, a node moving implausibly far).
- **Where:** `fem-study/results/<run>/` (git-ignored), with a manifest (settings, git commit, date), the mesh and snapshots for ParaView (VTU, XDMF), the bridge force as WAV, and the traces as NumPy files. Pictures are made from these files, never by re-running.

## How results are read

### Tools
- **ParaView** on the owner's PC for 3D (snapshots, debugging); a published three.js page for quick looks on a phone.
- **The spectra overlay:** spectra from several times, zoomable, against reference stick ladders (harmonic, stiff-string, longitudinal, and sums of partials for phantoms), with A − B between runs and a window-length slider. The owner's preferred view, read the way diffraction patterns are read against a reference card.
- **Compact derived views:** energy per mode over time (best as a residual against the chosen fade, so only transferred energy shows), the polarisation ellipse's tilt and ellipticity every period, tension summaries, total energy.
- **`analysis/`** (`npm run analyze`) for spectrograms and per-note measurements, so FEM runs and piano-lab renders are measured alike.

### Rules
- **Mechanical outputs are automatic; judgement is on demand.** Anything that needs pattern recognition (which peak is which partial, glide or inharmonicity curves built from peaks) is done by the owner or an agent looking at the raw spectra, not plotted automatically. A robust automatic tracker would be a project of its own.
- **Modes are identified by their shape** (projection onto the computed modes), not by frequency.
- **Every headline number is measured two independent ways,** for example inharmonicity from the eigenvalue solve and from spectral peaks, or glide predicted from the recorded tension and measured from the modes' phases. Agreement confirms it; disagreement is a finding.
- **The analysis is tested on dummy data with known answers,** including hard cases (close peaks, beating, a phantom on a partial, a partial at a node), before it's trusted on real runs.

A tour of these views with dummy data, which is a cartoon string and not predictions, was published for the owner as an artifact on 2026-12-09.

## Hypotheses to test
1. **Pitch glide and phantom partials grow as amplitude squared.**
2. **The supports decide how much the wire stretches:** if the wire slides at the agraffe and the bridge, the back lengths share the stretch and the glide is smaller; if it sticks, they don't. Readable from the back lengths' tension, and from the glide.
3. **Realistic supports split the two polarisations,** with eigen-polarisations tilted from vertical; hard plucks also precess (whirl) beyond what the split explains.
4. **The pluck-point gaps fill in** for hard plucks (energy transferred between modes), not for gentle ones.
5. **Phantoms land between the harmonic and stiff-string ladders,** and the strongest are pairs whose spatial patterns match a longitudinal mode (m − n = k) near its frequency, such as f7 + f8 near 3.9 kHz.
6. **The back lengths add faint lines** off the partial ladder.
7. **Torsion stays nearly empty**; if not, contact at the bridge pins is the likely cause.
8. **Audibility at middle C is open:** a glide of a few cents and phantoms 40–60 dB down may be at the edge of hearing. Settling that is part of the point.

## Later
- **Wound strings:** the instrument model stays a string with effective properties; a small slow 3D study of a few turns of core and winding, with contact, gives its stiffnesses, rotary inertia and losses. A whole wound string in 3D is out of reach. Whether that study uses our solver or a package (contact is where packages help most) is open.
- **The bridge and the soundboard,** moving, and the losses into them.
- **All three unison strings** under one hammer, coupled through the agraffe and the hammer.
- **Which model differences are audible** through the signal chain, compared against the 3D results.
