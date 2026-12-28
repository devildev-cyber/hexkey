"""Replays a plan and reports every step that would not work."""

from __future__ import annotations

from collections.abc import Mapping
from typing import Any

from checker.design import OPPOSITE, SIDES, Design, DesignProblem, Item


class Replay:
    def __init__(self, design: Design) -> None:
        self.design = design
        self.placed: dict[str, Item] = {}
        self.upside_down = False
        self.problems: list[str] = []

    def _stopped_by(self, item: Item, side: str) -> list[str]:
        return [other.id for other in self.placed.values() if item.is_stopped_by(other, side)]

    def _insert(self, item: Item, side: str, where: str) -> None:
        if side not in SIDES:
            self.problems.append(f"{where}: {item.id} has no side to come from")
            return
        if side == ("above" if self.upside_down else "below"):
            self.problems.append(f"{where}: {item.id} would have to come up through the floor")
        for other in self._stopped_by(item, side):
            self.problems.append(f"{where}: {item.id} hits {other} on its way in from {side}")
        self.placed[item.id] = item

    def _take(self, item_id: Any, kind: str, where: str) -> Item | None:
        item = self.design.items.get(item_id) if isinstance(item_id, str) else None
        if item is None or item.kind != kind:
            self.problems.append(f"{where}: there is no {kind} {item_id!r}")
            return None
        if item.id in self.placed:
            self.problems.append(f"{where}: {item.id} is already in place")
            return None
        return item

    def _is_held(self, panel: Item, before: Mapping[str, Item], added: list[Item]) -> bool:
        if any(panel.id in piece.joins for piece in added):
            return True
        return any(
            other.kind == "panel"
            and any(
                panel.is_stopped_by(other, side) and panel.is_stopped_by(other, OPPOSITE[side])
                for side in ("left", "front", "below")
            )
            for other in before.values()
        )

    def step(self, step: Mapping[str, Any], number: int) -> None:
        where = f"step {number}"
        if step["turn"]:
            self.upside_down = not self.upside_down
        if step["upside_down"] != self.upside_down:
            self.problems.append(f"{where}: says the wrong thing about which way up the build is")
        before = dict(self.placed)
        added: list[Item] = []
        panel_id, side = step["panel"], step["from"]

        for dowel_id in step["dowels"]:
            dowel = self._take(dowel_id, "dowel", where)
            if dowel is None:
                continue
            others = [panel for panel in dowel.joins if panel != panel_id]
            if len(others) != 1 or others[0] not in self.placed:
                self.problems.append(f"{where}: {dowel.id} has no panel to go into yet")
            self._insert(dowel, side or "", where)
            added.append(dowel)

        panel = self._take(panel_id, "panel", where) if panel_id is not None else None
        if panel is not None:
            if number == 1:
                if side is not None:
                    self.problems.append(f"{where}: the first panel cannot come from a side")
                self.placed[panel.id] = panel
            else:
                if not any(panel.touches(other) for other in before.values()):
                    self.problems.append(f"{where}: {panel.id} does not touch the build")
                self._insert(panel, side or "", where)

        for screw_id in step["screws"]:
            screw = self._take(screw_id, "screw", where)
            if screw is None:
                continue
            missing = [joined for joined in screw.joins if joined not in self.placed]
            if missing:
                self.problems.append(f"{where}: {screw.id} needs {missing[0]} to be there first")
            self._insert(screw, screw.side, where)
            added.append(screw)

        expected = panel is not None and number > 1 and not self._is_held(panel, before, added)
        if step["loose"] != expected:
            state = "held" if step["loose"] else "loose"
            self.problems.append(f"{where}: {panel_id} is {state}, but the plan says otherwise")

    def finish(self) -> None:
        missing = [item for item in self.design.items if item not in self.placed]
        if missing:
            self.problems.append("never put in place: " + ", ".join(missing))
        if self.upside_down:
            self.problems.append("the furniture is left standing upside down")


def can_leave(panel: Item, group: list[Item], hardware: list[Item]) -> bool:
    """Could `panel` have been the last one added to this group, with all their hardware?"""
    names = {item.id for item in group}
    within = [piece for piece in hardware if set(piece.joins) <= names]
    own = [piece for piece in within if panel.id in piece.joins]
    others = [item for item in group if item is not panel]
    rest = others + [piece for piece in within if piece not in own]
    everything = group + within
    for screw in (piece for piece in own if piece.kind == "screw"):
        if any(
            screw.is_stopped_by(other, screw.side) for other in everything if other is not screw
        ):
            return False
    dowels = [piece for piece in own if piece.kind == "dowel"]
    for side in SIDES:
        if any(dowel.is_stopped_by(other, side) for dowel in dowels for other in rest):
            continue
        if any(panel.is_stopped_by(other, side) for other in rest + dowels):
            continue
        return True
    return False


def check_plan(document: Mapping[str, Any], plan: Mapping[str, Any]) -> list[str]:
    """Everything wrong with a plan. An empty list means that it works."""
    try:
        design = Design(document, plan["parameters"])
    except DesignProblem as error:
        return [str(error)]
    match plan["outcome"]:
        case "found":
            replay = Replay(design)
            if not plan["steps"]:
                return ["the plan has no steps"]
            for number, step in enumerate(plan["steps"], start=1):
                replay.step(step, number)
            replay.finish()
            return replay.problems
        case "impossible":
            group = [design.items[name] for name in plan["locked"]]
            if not group:
                # Without a locked group, the claim is that some part would have to float.
                return (
                    ["the plan calls this impossible, but there is an order"]
                    if can_be_built(design)
                    else []
                )
            return [
                f"{panel.id} is called locked, but it can be put in last"
                for panel in group
                if can_leave(panel, group, design.hardware)
            ]
        case "gave-up":
            return []
        case other:
            return [f"unknown outcome {other!r}"]


def can_be_built(design: Design) -> bool:
    """Try to take the furniture apart in every way. Slow, but simple."""
    panels = design.panels
    failed: set[frozenset[str]] = set()

    def search(group: list[Item]) -> bool:
        if len(group) == 1:
            return True
        key = frozenset(item.id for item in group)
        if key in failed:
            return False
        for panel in group:
            rest = [item for item in group if item is not panel]
            if any(panel.touches(other) for other in rest) and can_leave(
                panel, group, design.hardware
            ):
                if search(rest):
                    return True
        failed.add(key)
        return False

    return search(panels)
