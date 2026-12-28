# Architecture

```text
design (panels, joints, hardware) or imported mesh
        |
  geometry   exact solids, contact and collision
        |
  planner    movements, groups, order, turns, tools
        |
  checker    separate program: replays every step and rejects bad ones
        |
  drawing    viewpoint, hidden lines, arrows, callouts  ->  SVG and PDF
        |
  web app    design editor, 3D preview, manual editor
```

| Part | Language | Job |
|---|---|---|
| `geometry/`, `planner/` | C++20 | The heavy search. Command-line program with JSON input and output. |
| `checker/` | Python | A slow, simple second opinion, used in tests and before export. |
| `drawing/` | C++20 | Vector line drawings with hidden lines removed. |
| `web/` | TypeScript, React, Three.js | Editor and preview. The manual is printed to PDF by the browser. |

C++ fits because the search tests very many movements, and established geometry libraries are written in it.
Any library is stored in the repository, so that a build needs no network.

## Testing

- **Small designs:** try every order and compare with the planner.
- **Impossible designs:** interlocked parts must give "impossible", with the parts that block each other.
- **Planted mistakes:** take a mistake-proof design, move one hole, and expect a warning.

## Known technical risks

- **Growth.** Six parts have 720 orders and twelve have 479 million. Working backwards from the finished piece
  and remembering states avoids most of that, but groups add many more choices.
- **Parts that touch.** Nearly all furniture parts touch. Contact must never count as collision, which is why
  positions are exact.
- **Drawing quality** cannot be fully tested by a program. Plan time to look at the output.
