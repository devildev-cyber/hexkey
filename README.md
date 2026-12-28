# Hexkey

Hexkey turns a flat-pack furniture design into an assembly manual that is **checked to work**.

A small furniture maker describes a cabinet in a text file. Hexkey finds an order in which every part can
really be put in place, lets a second program replay that order, and draws each step. Change the width, and a
correct new manual is ready to print a moment later.

![The web app: sizes on the left, the furniture in 3D, and the manual page for the same step](docs/screenshot.png)

- **Which order works?** For the six-part cabinet in `experiments/`, 32 of 720 orders are possible. The obvious
  one fails: once both sides stand in the bottom board, the shelf cannot get in.
- **Is there an order at all?** If not, Hexkey proves it and names the parts that lock each other. "Impossible"
  and "no answer within the time limit" are different results and are never mixed up.
- **Is the manual right?** A manual is only drawn for a plan that the separate checker has replayed step by step.

## Status

Version 0.1.0, the baseline of the [roadmap](docs/roadmap.md). It works for furniture made of straight boards
with grooves, dowels and screws. Five samples are included. One of them, a dowelled table, cannot be built one
part at a time on purpose.

Known limits:

- Parts are added **one at a time in straight lines** along the six main directions. No tilting, no movements
  with a bend in them, and no groups that are built separately and joined later. A design that needs one of these
  is reported as impossible *for single parts in straight lines*.
- For large designs the order works but is often not shown to be the best one, and Hexkey says so. In a test with a
  shelf wall of 27 boards the search for a better order stopped at its limit after 3 seconds.
- Boards, cuts and tongues are rectangular and at right angles. At most 40 boards, and 62 boards and hardware
  groups together.
- Dowels, screws and their holes are treated as square, as wide as the real diameter.
- The build stands upright or upside down. Laying it on its side or its back is not considered.
- Not checked: room for a screwdriver, whether the unfinished piece tips over, and strength.
- Hexkey does not yet warn when a customer could build it wrong. Only the experiment does.
- Letters outside Western European alphabets are printed as "?" in the PDF.

## Run it

You need a C++20 compiler, CMake 3.22, Python 3.12 and Node.js 22.13, or newer versions of these.

```sh
scripts/install-tools.sh    # optional: a pinned Node.js and the test tools, inside .tools
scripts/build.sh
./hexkey serve              # opens the web app at http://127.0.0.1:8707/
```

The server answers only the computer it runs on. Designs are not stored and not sent anywhere.

Without the web app, a manual takes one command. Sizes are in tenths of a millimetre:

```sh
scripts/build.sh core
./hexkey manual samples/bookcase.json --set width=6000 --output bookcase.pdf
```

To describe your own furniture, start from a file in `samples/` and read
[docs/design-format.md](docs/design-format.md). The web app opens it with "Open a file" and shows mistakes with
their line numbers.

### Without general internet access

Nothing is downloaded while building the C++ part, because it uses only the standard library. The rest comes from
npm and PyPI, and works through mirrors set in the usual npm and pip settings. Then:

- Use the installed Node.js and run `scripts/install-tools.sh python`, which skips the download from nodejs.org.
- If CMake is missing, `pip install cmake` in a virtual environment provides it.
- For the browser tests, set `HEXKEY_BROWSER` to an installed Chrome or Chromium, for example
  `HEXKEY_BROWSER=/usr/bin/google-chrome`.

## Check it

```sh
scripts/check.sh            # everything
scripts/check.sh --fast     # without the sanitizers and the browser tests
```

This covers formatting, lints, builds with warnings as errors, C++ tests, tests of the checker, the server and the
PDF files, the C++ tests again with memory and undefined-behaviour checks, and the web app in a real browser. The
browser tests use the Chromium of Playwright (`npx playwright install chromium` in `web/`) or `HEXKEY_BROWSER`.

## Read more

- [docs/semantics.md](docs/semantics.md): what a valid manual is, and what a good one is
- [docs/design-format.md](docs/design-format.md): how to describe furniture
- [docs/architecture.md](docs/architecture.md): how it is built and tested
- [docs/roadmap.md](docs/roadmap.md): what comes next
