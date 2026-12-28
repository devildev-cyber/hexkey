# Hexkey

Hexkey turns a flat-pack furniture design into an assembly manual that is **proved to work**.

A small furniture maker designs a cabinet. Hexkey finds an order in which every part can really be put in
place, draws each step, counts the screws, and warns when a customer could build it wrong.

- **Which order works?** For the six-part cabinet in `experiments/`, 32 of 720 orders are possible. The obvious
  one fails: once both sides stand in the bottom board, the shelf cannot get in.
- **Can it be built wrong?** With tongues centred on the shelf, the shelf also fits back to front, and the
  cable cut-out ends up at the front.
- **Is every step drawable?** Each step shows the new part, where it goes and what holds it.

## Principles

1. **No step without a path.** Every part has a checked movement from outside to its final place.
2. **A manual is for a person.** The best order is easy to hold, turn and reach, not only free of collisions.
3. **Mistakes are design problems.** Hexkey reports how a customer can go wrong and when they would notice.
4. **Exact shapes.** Positions are whole units, so two parts touch or overlap, never "almost".

## Status

Design stage. The prototype needs only a C++20 compiler:

```sh
g++ -std=c++20 -O2 experiments/order.cpp -o order
./order            # find a build order and check for wrong orientations
./order centred    # the same cabinet with the shelf tongues centred
```

- [docs/semantics.md](docs/semantics.md): what a valid manual is
- [docs/architecture.md](docs/architecture.md): components and technology
- [docs/roadmap.md](docs/roadmap.md): the order of work
