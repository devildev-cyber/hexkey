# Architecture

```text
design file + chosen sizes
        |
  geometry   reads and checks the design, works out exact boxes
        |
  planner    finds an order, or proves that there is none
        |
  checker    separate program: replays every step and rejects bad plans
        |
  drawing    hidden lines, arrows, parts list  ->  SVG pages and PDF
        |
  server     runs the programs above, answers this computer only
        |
  web        sizes, 3D view, steps, print
```

| Folder | Language | Job |
|---|---|---|
| `geometry/`, `planner/`, `drawing/`, `cli/` | C++20 | The program `hexkey-core`: `check`, `scene`, `plan` and `manual`, with files in and out. |
| `checker/` | Python | A slow, simple second opinion. It shares no code with the C++ part and reads the design file itself. |
| `server/` | Python | Runs `hexkey-core` and the checker, and serves the web app. Also the `./hexkey manual` command. |
| `web/` | TypeScript, React, Three.js | Everything on screen. It contains no assembly rules of its own. |

The C++ and Python programs use only their standard libraries. Nothing has to be downloaded or stored in the
repository to build them. JSON, PDF and SVG are simple enough here that own readers and writers are smaller than the
work of keeping a library up to date.

## Planner

A state is the set of placed parts and hardware groups, plus whether the build stands upside down. It fits in one
64-bit word, which is why a design has at most 62 of these items. The same state is reached by many orders, and is
examined once.

1. **Can it be built at all?** Take the finished furniture apart, always removing any part that can leave. This needs
   no search, and it proves "impossible". See [semantics.md](semantics.md).
2. **Any order.** A search backwards from the finished furniture, which remembers states that failed.
3. **A better order.** Small changes to the first order, for at most two seconds.
4. **The best order.** Dijkstra's algorithm over states, where the cost is the list of counts in
   [semantics.md](semantics.md). When it finishes, no better order exists. When it reaches its limit, the best order
   so far is kept and marked as not proven.

For ordinary furniture the last search takes milliseconds. It becomes long when many parts do not depend on each other.

## Checker

`python3 -m checker DESIGN PLAN` works out the sizes again, replays each step with its own collision test, and
compares what the plan says about loose parts and turns. For "impossible" it confirms that none of the locked parts
can leave the group. The server runs it before any manual is drawn, and shows no manual when it objects. "Best" is not
confirmed by the checker. The tests confirm it for small designs by trying every order.

## Drawing

The camera has no perspective, so equal lengths stay equal. For each edge, every box is asked which part of the edge
it covers. The answer is exact, so lines end where they should. Faces are painted from back to front. The same list of
lines, areas and texts becomes SVG for the screen and PDF for paper, which keeps both identical.

The PDF comes from `hexkey-core` and not from the browser, so that the command line gives the same manual. Printing
in the browser uses the SVG pages.

## Server

It listens on 127.0.0.1 and accepts only requests that name this address, so that other web sites cannot reach it
through the browser. Requests are limited in size, two run at a time, and each program that it starts is stopped after
30 seconds. A design lives in a temporary folder for as long as one request takes.

## Testing

- **Small designs:** the planner's answer and cost equal those of trying every order. The designs are random.
- **Planner against checker:** the checker accepts every plan for random designs and all samples, and rejects plans that
  were damaged on purpose.
- **Impossible designs:** interlocked parts give "impossible", with the parts that block each other.
- **Hidden lines:** compared with following single rays through random scenes.
- **Pages:** nothing leaves the page and no text covers another, for all samples at their smallest and largest sizes.
- **PDF and SVG:** read back with other programs, and must contain the same words.
- **Web app:** in a real browser with the real planner, including a new width and the printed pages.

## Rules for changes

- Contact is never a collision, and positions stay whole numbers.
- "Impossible" is only said with a proof. Running out of time is "gave up".
- No manual without a checked plan.
- The checker stays independent. Do not import, generate or copy code between it and the planner.
- A rule in [semantics.md](semantics.md) that turns out to be wrong is changed there first, with the reason. It is
  never bent to make a test pass.
- Every fixed fault gets a test that fails without the fix.
- `scripts/check.sh` passes before a change is shared.

## Known technical risks

- **Growth.** Remembering states makes straight movements manageable. Groups and movements with several stages will add
  many more choices.
- **Imported shapes.** Exact whole-number positions work for boards. Imported meshes will need the same care for parts
  that touch.
- **Drawing quality** cannot be fully tested by a program. Look at the output after every change.
