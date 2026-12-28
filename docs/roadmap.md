# Roadmap

## Baseline: a small product that works (done, version 0.1.0)

**B0.** Panels, dowels and screws described in a JSON file, five sample pieces, exact collision checks.
**B1.** Planner for straight movements, and the separate checker.
**B2.** Line drawings for each step, a parts list and PDF output.
**B3.** Web app: change sizes, see the furniture in 3D, step through the manual.
*Done:* someone can change a cabinet's width in the browser and print a correct new manual. A browser test does
exactly that.

## Milestones (not started)

**M1. Real shapes.** (a) Angled and curved parts. (b) Exact collision tests that stay correct when parts touch.
(c) Import from CAD programs through STL and 3MF.
*Hard part:* imported meshes have gaps and tiny errors, and furniture parts always touch.

**M2. Real movements.** (a) Tilting a part into place. (b) Paths with several stages, such as in and then down.
(c) Groups built separately and joined later.
*Hard part:* the search space. *Done when* a drawer cabinet with 25 parts is planned in under a minute.

**M3. Real people.** (a) Does the unfinished piece stay up? (b) As few turns as possible. (c) One person or two.
*Hard part:* combining these goals without hiding a trade-off from the maker.

**M4. Tools and hardware.** (a) Room to turn a hex key or screwdriver. (b) Which screws stay loose until later.
*Done when* Hexkey rejects a design where a screw can be seen but not reached.

**M5. Drawings that explain.** (a) A viewpoint that shows every new part. (b) Exploded views and arrows. (c) Labels
and enlarged details that never overlap.
*Hard part:* sometimes no single view works, and the step needs two.

**M6. Mistake-proofing.** (a) Turned, mirrored and swapped parts. (b) When the customer would notice, and what must
be undone. (c) Suggest the smallest design change that prevents it, and prove that it works.
*Done when* a planted mistake in each sample is found and fixed by a suggestion.

**M7. Product families.** (a) One design in 40 sizes. (b) Which sizes can share a manual. (c) After a design change,
which steps and drawings are affected.
*Hard part:* a wider cabinet can need a different order.

**M8. After the sale.** (a) An interactive manual that works offline on a phone. (b) Replace one broken part with as
little dismantling as possible. (c) Pack all parts into the smallest carton, in the order they are needed.

M1 and M2 come first. After that the order is open.

## Out of scope

Strength calculations, safety certification, and robot assembly.
