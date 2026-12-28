"""Reads a design file into a grid of cells."""

from __future__ import annotations

import ast
from bisect import bisect_left
from collections.abc import Iterable, Mapping
from dataclasses import dataclass, field
from typing import Any

SIDES = {
    "left": (0, -1),
    "right": (0, 1),
    "front": (1, -1),
    "back": (1, 1),
    "below": (2, -1),
    "above": (2, 1),
}
OPPOSITE = {
    "left": "right",
    "right": "left",
    "front": "back",
    "back": "front",
    "below": "above",
    "above": "below",
}

Cell = tuple[int, int, int]
Corners = tuple[tuple[int, int, int], tuple[int, int, int]]


class DesignProblem(Exception):
    """The design cannot be read the way the plan claims."""


def calculate(formula: int | str, sizes: Mapping[str, int]) -> int:
    """Work out a length. Only whole numbers, names and + - * / are allowed."""
    if isinstance(formula, bool):
        raise DesignProblem(f"{formula!r} is not a length")
    if isinstance(formula, int):
        return formula
    if not isinstance(formula, str):
        raise DesignProblem(f"{formula!r} is not a length")

    def visit(node: ast.expr) -> int:
        match node:
            case ast.Constant(value=int() as value) if not isinstance(value, bool):
                return value
            case ast.Name(id=name) if name in sizes:
                return sizes[name]
            case ast.UnaryOp(op=ast.USub(), operand=operand):
                return -visit(operand)
            case ast.BinOp(left=left, op=operator, right=right):
                a, b = visit(left), visit(right)
                match operator:
                    case ast.Add():
                        return a + b
                    case ast.Sub():
                        return a - b
                    case ast.Mult():
                        return a * b
                    case ast.Div() if b != 0 and a % b == 0:
                        return a // b
        raise DesignProblem(f"cannot work out {formula!r}")

    try:
        return visit(ast.parse(formula.strip(), mode="eval").body)
    except SyntaxError as error:
        raise DesignProblem(f"cannot work out {formula!r}") from error


@dataclass
class Item:
    """A panel or a group of equal dowels or screws, at its final place."""

    id: str
    kind: str  # "panel", "dowel" or "screw"
    cells: set[Cell] = field(default_factory=set)
    #: Panels only: the cells before the holes were drilled.
    whole: set[Cell] = field(default_factory=set)
    #: Hardware only: the two panels it joins, and for screws the side they are driven from.
    joins: tuple[str, str] = ("", "")
    side: str = ""
    axis: int = 0
    _lines: dict[int, dict[tuple[int, int], tuple[int, int]]] = field(default_factory=dict)

    def lines(self, axis: int) -> dict[tuple[int, int], tuple[int, int]]:
        """For every line of cells along an axis: the first and last cell of this item."""
        if axis not in self._lines:
            found: dict[tuple[int, int], tuple[int, int]] = {}
            for cell in self.cells:
                line = (cell[(axis + 1) % 3], cell[(axis + 2) % 3])
                here = cell[axis]
                first, last = found.get(line, (here, here))
                found[line] = (min(first, here), max(last, here))
            self._lines[axis] = found
        return self._lines[axis]

    def is_stopped_by(self, other: Item, side: str) -> bool:
        """Would `other` be hit if this item came in from `side`?

        On its way in, every cell passes over all cells further out on its line. So the item
        collides exactly when the other one has a cell further out than its own innermost cell.
        """
        axis, direction = SIDES[side]
        theirs = other.lines(axis)
        for line, (first, last) in self.lines(axis).items():
            if line not in theirs:
                continue
            their_first, their_last = theirs[line]
            if direction > 0 and their_last > first:
                return True
            if direction < 0 and their_first < last:
                return True
        return False

    def touches(self, other: Item) -> bool:
        for x, y, z in self.whole:
            for near in (
                (x - 1, y, z),
                (x + 1, y, z),
                (x, y - 1, z),
                (x, y + 1, z),
                (x, y, z - 1),
                (x, y, z + 1),
            ):
                if near in other.whole:
                    return True
        return False


def _box(entry: Mapping[str, Any], sizes: Mapping[str, int]) -> Corners:
    at = [calculate(value, sizes) for value in entry["at"]]
    size = [calculate(value, sizes) for value in entry["size"]]
    return (at[0], at[1], at[2]), (at[0] + size[0], at[1] + size[1], at[2] + size[2])


def _pin(entry: Mapping[str, Any], at: list[int], sizes: Mapping[str, int]) -> list[Corners]:
    """The bars that make up one dowel or screw."""

    def bar(axis: int, direction: int, width: int, start: int, end: int) -> Corners:
        low = [value - width // 2 for value in at]
        high = [value + width // 2 for value in at]
        ends = sorted((at[axis] + direction * start, at[axis] + direction * end))
        low[axis], high[axis] = ends
        return (low[0], low[1], low[2]), (high[0], high[1], high[2])

    width = calculate(entry["diameter"], sizes)
    length = calculate(entry["length"], sizes)
    if entry["type"] == "dowel":
        return [bar("xyz".index(entry["along"]), 1, width, -length // 2, length // 2)]
    axis, outward = SIDES[entry["from"]]
    head = calculate(entry["head_height"], sizes)
    return [
        bar(axis, -outward, calculate(entry["head_diameter"], sizes), 0, head),
        bar(axis, -outward, width, head, length),
    ]


class Design:
    """The furniture as items made of grid cells."""

    def __init__(self, document: Mapping[str, Any], parameters: Mapping[str, int]) -> None:
        sizes = {
            entry["id"]: calculate(entry["value"], {}) for entry in document.get("parameters", [])
        }
        if set(sizes) != set(parameters):
            raise DesignProblem("the plan was made for a design with other parameters")
        sizes.update(parameters)
        for entry in document.get("sizes", []):
            sizes[entry["id"]] = calculate(entry["value"], sizes)

        panels: list[tuple[str, Corners, list[Corners], list[Corners]]] = []
        for entry in document["panels"]:
            cuts = [_box(cut, sizes) for cut in entry.get("cuts", [])]
            tongues = [_box(tongue, sizes) for tongue in entry.get("tongues", [])]
            panels.append((entry["id"], _box(entry, sizes), cuts, tongues))
        hardware: list[tuple[Mapping[str, Any], list[Corners]]] = []
        for entry in document.get("hardware", []):
            bars: list[Corners] = []
            for position in entry["at"]:
                bars += _pin(entry, [calculate(value, sizes) for value in position], sizes)
            hardware.append((entry, bars))

        everything: list[Corners] = []
        for _, main, cuts, tongues in panels:
            everything += [main, *cuts, *tongues]
        for _, bars in hardware:
            everything += bars
        self._surfaces = [
            sorted({corner[axis] for box in everything for corner in box}) for axis in range(3)
        ]

        self.items: dict[str, Item] = {}
        for panel_id, main, cuts, tongues in panels:
            cells = self._cells([main]) - self._cells(cuts) | self._cells(tongues)
            self.items[panel_id] = Item(panel_id, "panel", set(cells), cells)
        for entry, bars in hardware:
            cells = self._cells(bars)
            item = Item(entry["id"], entry["type"], cells)
            if item.kind == "dowel":
                item.joins = (entry["joins"][0], entry["joins"][1])
                item.axis = "xyz".index(entry["along"])
            else:
                item.joins = (entry["through"], entry["into"])
                item.side = entry["from"]
                item.axis = SIDES[item.side][0]
            joined = [self.items[panel] for panel in item.joins]
            if not cells <= joined[0].whole | joined[1].whole:
                raise DesignProblem(f"{item.id} sticks out of the panels it joins")
            for panel in joined:
                panel.cells -= cells
            self.items[item.id] = item
        self._check_places()

    def _cells(self, boxes: Iterable[Corners]) -> set[Cell]:
        cells: set[Cell] = set()
        for low, high in boxes:
            spans = [
                range(
                    bisect_left(self._surfaces[axis], low[axis]),
                    bisect_left(self._surfaces[axis], high[axis]),
                )
                for axis in range(3)
            ]
            cells.update((x, y, z) for x in spans[0] for y in spans[1] for z in spans[2])
        return cells

    def _check_places(self) -> None:
        owner: dict[Cell, str] = {}
        for item in self.items.values():
            for cell in item.cells:
                if cell in owner:
                    raise DesignProblem(f"{item.id} and {owner[cell]} take up the same space")
                owner[cell] = item.id

    @property
    def panels(self) -> list[Item]:
        return [item for item in self.items.values() if item.kind == "panel"]

    @property
    def hardware(self) -> list[Item]:
        return [item for item in self.items.values() if item.kind != "panel"]
