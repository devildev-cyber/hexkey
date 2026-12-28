"""The planner and the checker must agree, and the checker must notice bad plans."""

import copy
import json
import subprocess
import sys

import pytest
from conftest import BUILD, ROOT, SAMPLES, run_core

from checker.design import Design, DesignProblem, calculate
from checker.replay import can_be_built, check_plan


@pytest.mark.parametrize("path", SAMPLES, ids=lambda path: path.stem)
def test_samples_replay_at_every_extreme(path, make_plan):
    text = path.read_text("utf-8")
    document = json.loads(text)
    settings = [[]]
    for parameter in document["parameters"]:
        settings.append(["--set", f"{parameter['id']}={parameter['min']}"])
        settings.append(["--set", f"{parameter['id']}={parameter['max']}"])
    for options in settings:
        plan = make_plan(text, *options)
        assert plan["outcome"] == ("impossible" if path.stem == "dowelled-table" else "found")
        assert check_plan(document, plan) == []


def test_random_designs_agree(request, make_plan):
    seed = request.config.getoption("--random-seed")
    rounds = request.config.getoption("--rounds")
    designs = subprocess.run(
        [str(BUILD / "hexkey-random"), str(seed), str(rounds)],
        capture_output=True,
        text=True,
        check=True,
    ).stdout.splitlines()
    assert len(designs) == rounds
    outcomes = {"found": 0, "impossible": 0}
    for text in designs:
        document = json.loads(text)
        plan = make_plan(text)
        outcomes[plan["outcome"]] += 1
        assert check_plan(document, plan) == [], text
        buildable = can_be_built(Design(document, {}))
        assert buildable == (plan["outcome"] == "found"), text
    assert min(outcomes.values()) > 0


def storage_box(make_plan):
    text = (ROOT / "samples" / "storage-box.json").read_text("utf-8")
    return json.loads(text), make_plan(text)


def test_every_swap_of_two_steps_is_judged(make_plan):
    """Swapping steps must be refused unless the result is a real order as well."""
    document, plan = storage_box(make_plan)
    refused = 0
    for i in range(len(plan["steps"]) - 1):
        changed = copy.deepcopy(plan)
        steps = changed["steps"]
        steps[i], steps[i + 1] = steps[i + 1], steps[i]
        refused += check_plan(document, changed) != []
    assert refused >= 6


def test_wrong_sides_are_refused(make_plan):
    document, plan = storage_box(make_plan)
    number = next(i for i, step in enumerate(plan["steps"]) if step["panel"] == "floor")
    for side in ("left", "right", "above", "below"):
        if side == plan["steps"][number]["from"]:
            continue
        changed = copy.deepcopy(plan)
        changed["steps"][number]["from"] = side
        assert any("floor hits" in problem for problem in check_plan(document, changed)), side


@pytest.mark.parametrize(
    ("change", "message"),
    [
        (lambda steps: steps.pop(), "upside down"),
        (lambda steps: steps.pop(2), "never put in place"),
        (lambda steps: steps.insert(3, copy.deepcopy(steps[2])), "already in place"),
        (lambda steps: steps[2]["screws"].clear(), "never put in place"),
        (lambda steps: steps[2].update(loose=True), "plan says otherwise"),
        (lambda steps: steps[2].update(upside_down=True), "which way up"),
        (lambda steps: steps[2].update(panel="lid"), "there is no panel"),
        (lambda steps: steps[2].update({"from": None}), "no side to come from"),
    ],
)
def test_damaged_plans_are_refused(make_plan, change, message):
    document, plan = storage_box(make_plan)
    change(plan["steps"])
    assert any(message in problem for problem in check_plan(document, plan))


def test_a_false_claim_of_impossible_is_refused(make_plan):
    document, plan = storage_box(make_plan)
    plan.update(outcome="impossible", locked=["front-wall", "left-wall"])
    assert check_plan(document, plan) != []
    plan["locked"] = []
    assert check_plan(document, plan) == ["the plan calls this impossible, but there is an order"]


def test_a_design_changed_after_planning_is_refused(make_plan):
    """The rail grows down into the shoe shelf."""
    text = (ROOT / "samples" / "bench.json").read_text("utf-8")
    document, plan = json.loads(text), make_plan(text)
    assert check_plan(document, plan) == []
    rail = next(panel for panel in document["panels"] if panel["id"] == "rail")
    rail["size"][2] = 3500
    rail["at"][2] = "seat_at - 3500"
    assert "take up the same space" in check_plan(document, plan)[0]


def test_formulas():
    assert calculate("(width - 2 * side) / 4", {"width": 100, "side": 10}) == 20
    for bad in ("1 / 3", "x", "2 ** 3", "abs(1)", "1.5", "True", "", "1 if 1 else 2"):
        with pytest.raises(DesignProblem):
            calculate(bad, {})


def test_the_command_line(tmp_path):
    design = ROOT / "samples" / "bench.json"
    plan = tmp_path / "plan.json"
    plan.write_text(run_core("plan", design.read_text("utf-8")).stdout, "utf-8")
    command = [sys.executable, "-m", "checker", design, plan]
    good = subprocess.run(command, cwd=ROOT, capture_output=True, text=True)
    assert (good.returncode, good.stdout) == (0, "checked: found, 5 steps\n")
    damaged = json.loads(plan.read_text("utf-8"))
    damaged["steps"].pop()
    plan.write_text(json.dumps(damaged), "utf-8")
    assert subprocess.run(command, cwd=ROOT, capture_output=True, text=True).returncode == 1
