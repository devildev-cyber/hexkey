# Design format

A design is one JSON file. The files in `samples/` show everything below in use.

```json
{
  "format": "hexkey-design/1",
  "name": "Two boards",
  "description": "A shelf on a side.",
  "units": "0.1 mm",
  "parameters": [
    {"id": "width", "label": "Width", "value": 6000, "min": 3000, "max": 9000, "step": 10}
  ],
  "sizes": [{"id": "board", "value": 180}],
  "panels": [
    {"id": "side", "name": "Side", "at": [0, 0, 0], "size": ["board", 3000, 5000]},
    {"id": "shelf", "name": "Shelf", "at": ["board", 0, 2000], "size": ["width - board", 3000, "board"]}
  ],
  "hardware": [
    {
      "id": "shelf-dowels", "type": "dowel", "name": "Dowel 8 × 30 mm",
      "joins": ["side", "shelf"], "along": "x", "diameter": 80, "length": 300,
      "at": [["board", 500, 2090], ["board", 2500, 2090]]
    }
  ]
}
```

## Lengths

All lengths are whole tenths of a millimetre, up to 10 m. A list of three is always right, back, up: x from left to
right, y from front to back, z from below to above. Every position is a position in the finished furniture, also for
cuts, tongues and hardware. Nothing is relative to a board.

Wherever a length is expected, a text such as `"height - 2 * board"` works too. It may use whole numbers, the names
of parameters and earlier sizes, `+ - * /` and brackets. A division must come out even; otherwise the design is
refused instead of being rounded.

## Parts of the file

- **parameters:** what someone can change. `value` is the default, and `min`, `max` and `step` limit the choice.
- **sizes:** names for lengths that follow from the parameters.
- **panels:** boards, at most 40. `at` is the corner at the left, front and bottom, and `size` the lengths from
  there. Optional `cuts` are removed, and optional `tongues` are added. Both are lists of `at` and `size`.
- **hardware:** groups of equal dowels or screws between two panels, with up to 64 positions each.
  - `"type": "dowel"`: `joins` names the two panels, `along` is `"x"`, `"y"` or `"z"`, and each position is the
    middle of a dowel, on the surface where the panels meet.
  - `"type": "screw"`: goes `through` one panel `into` another, driven `from` a side (`left`, `right`, `front`,
    `back`, `below` or `above`). `length` includes the head. Each position is the centre of the outside of the head,
    which sits level with the surface. `head_diameter` and `head_height` describe the head.

An `id` starts with a small letter and has small letters and digits after it. Parameters and sizes may also use `_`,
panels and hardware may use `-`. Diameters, and the length of dowels, must be even numbers so that the middle is a
whole number. Holes for hardware are cut automatically.

## What is refused

Hexkey reads the whole file, reports every problem that it can find with its line number, and never guesses. It
refuses unknown or repeated names, sizes that are not positive, panels that share volume or fall apart, dowels and
screws that miss their panels, come out of them or hit each other, and parts that touch nothing. The same checks run
again after every change of a parameter.
