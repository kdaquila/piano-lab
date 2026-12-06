# The soundboard: how a piano's board is built, and where its strings meet it

A piano's strings end on bridges glued to its soundboard, a large, thin spruce board with ribs glued across its underside. The board is what turns the strings' motion into the sound you hear. piano-lab describes each piano's board the way its maker builds it, and works out where every key's strings meet it from how long they are.

*So far the board is described, drawn and its modes solved; you don't hear it yet. Putting the strings on it in place of today's stand-in bridge comes next (milestone 6).*

## Seeing it
**Settings → Soundboard** draws the board from above, with the strings starting at the bottom (on a grand, where the keyboard is; on an upright, the top of the board):

- **The outline:** a grand's board follows its case: the straight spine on the bass side, the front edge along the keyboard, the short cheek on the treble side, and the curved bent side round to the tail. An upright's board is a rectangle.
- **The ribs:** the bars glued across the board's grain, which stiffen it.
- **Every key's strings,** from where they start (the agraffes or capo bar, beyond the board's front edge) to where they meet their bridge. The bass strings, darker, cross over the others to the bass bridge.
- **The two bridges,** through the points where each key's strings meet them.

Under the drawing, piano-lab says what it has found of how the board vibrates: how many **modes** (the ways the whole board rings, each at its own frequency) it has below its **rib cutoff**, the frequency above which waves get trapped between the ribs and the board stops ringing as a whole, and the lowest few. Solving them takes a second or a few, in the background, and starts again whenever the board or a string's length changes (a solve still running is dropped). Real ribs put the cutoff at about 1 to 1.5 kHz; closer ribs raise it, and solving gets far slower, so piano-lab solves up to 2 kHz at most and says so when the cutoff is higher.

The drawing follows every change as you make it, the strings' lengths included: lengthen a string (**Settings → Strings → Speaking length**) and its bridge point moves along it. A key whose strings end off the board is drawn in red and named under the drawing.

## Choosing a piano's board
**Piano** picks a whole piano at once, its [strings](strings.md) and its board, which fit each other:

- **Concert grand (Steinway D):** from Chabassier and Duruflé's model of a Steinway D (INRIA report RT-0425, 2012), the same report its strings come from: its outline, its ribs' angle, and where each key's strings meet the bridges. It has 17 ribs, as Boutillon and Ege count on a Steinway D, and the report's spruce and thicknesses: 9 mm in the middle thinning to 6 mm at the rim.
- **Smaller grand (Steinway B):** no published description of its board was found, so it's the concert grand's, shortened as the B's case is.
- **Upright (Nyström):** no published description of its board was found, so it's an upright's measured by Ege, Boutillon and Rébillat (Journal of Sound and Vibration, 2013): 1.39 m by 0.91 m and 8 mm thick, with 11 ribs, and bridges 3 cm high in the treble and 5.5 cm in the bass. Its strings lie as an upright's typically do.

## Designing your own
Under **Settings → Soundboard** (millimetres and degrees):

- **Outline:** the board's **width** along its front edge, its **length** along the spine, the **cheek** (the short straight treble side at the front), the **tail** (from the spine to where the bent side meets it), and the bent side's curve: it leaves the cheek heading for a point (**bent side heads to**, across and along), and meets the tail running along it, turning from **tail curve** beyond the tail's end. Set the cheek to the whole length and the tail to the whole width for an upright's rectangle.
- **Ribs:** how many, how far apart, their angle from the front edge, their width and their height. They're centred on the board, and run its grain across.
- **The board and its spruce:** its thickness in the middle and at the rim (boards are thinned toward their edges), and the spruce's density and stiffness: along the grain, across it, in shear, and its Poisson ratio.
- **Bridges:** the treble and bass bridges' heights, and their width. They're beech, glued on top of the board through every key's bridge point.
- **How the strings lie:** each key's strings start on one straight line, given where it crosses the spine and its slope. The lowest keys cross over to the bass bridge (**keys on the bass bridge**); for the bass and the treble, the lowest and highest key's strings each have a start along that line and an angle (positive toward the treble), and the keys between are spread evenly. Each key's strings run from their start for their speaking length, and meet their bridge there.

Changing any of these makes the piano **Your own design**.
