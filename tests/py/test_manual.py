"""The manual files must be valid for programs that did not write them."""

import json
import xml.etree.ElementTree as ElementTree
from pathlib import Path

import pypdfium2
import pytest
from conftest import ROOT, SAMPLES, run_core

BUILDABLE = [path for path in SAMPLES if path.stem != "dowelled-table"]


@pytest.mark.parametrize("path", BUILDABLE, ids=lambda path: path.stem)
def test_pdf_and_svg_show_the_same_manual(path: Path, make_plan, tmp_path):
    text = path.read_text("utf-8")
    plan = make_plan(text)
    plan_file = tmp_path / "plan.json"
    plan_file.write_text(json.dumps(plan), "utf-8")
    pdf_file = tmp_path / "manual.pdf"
    result = run_core("manual", text, "--plan", str(plan_file), "--output", str(pdf_file))
    assert result.returncode == 0, result.stderr
    drawings = json.loads(run_core("manual", text, "--plan", str(plan_file), "--svg", "yes").stdout)

    pdf = pypdfium2.PdfDocument(pdf_file)
    assert len(pdf) == len(drawings) == 2 + (len(plan["steps"]) + 1) // 2
    for page, svg in zip(pdf, drawings, strict=True):
        root = ElementTree.fromstring(svg)
        in_svg = [node.text for node in root.iter("{http://www.w3.org/2000/svg}text")]
        in_pdf = page.get_textpage().get_text_bounded().split()
        assert sorted(" ".join(in_svg).split()) == sorted(in_pdf)
        # The page is not blank: something dark was painted.
        assert min(bytes(page.render(scale=0.5).buffer)) < 100


@pytest.mark.parametrize(
    "path", [*BUILDABLE, ROOT / "tests/designs/cabinet.json"], ids=lambda path: path.stem
)
def test_the_cover_matches_the_design(path: Path, make_plan, tmp_path):
    text = path.read_text("utf-8")
    plan = make_plan(text)
    plan_file = tmp_path / "plan.json"
    plan_file.write_text(json.dumps(plan), "utf-8")
    result = run_core("manual", text, "--plan", str(plan_file), "--svg", "yes")
    cover, *_, last = (
        [node.text for node in ElementTree.fromstring(svg).iter("{http://www.w3.org/2000/svg}text")]
        for svg in json.loads(result.stdout)
    )
    assert cover[cover.index("steps") - 1] == str(len(plan["steps"]))
    assert str(len(plan["steps"])) in last
    kinds = {piece["type"] for piece in json.loads(text)["hardware"]}
    tools = next(line for line in cover if line.startswith("You need"))
    assert ("screwdriver" in tools) == ("screw" in kinds)
    assert ("hammer" in tools) == ("dowel" in kinds)


def test_a_plan_for_another_design_is_refused(make_plan, tmp_path):
    bench, box = (
        next(path for path in SAMPLES if path.stem == name).read_text("utf-8")
        for name in ("bench", "storage-box")
    )
    plan_file = tmp_path / "plan.json"
    plan_file.write_text(json.dumps(make_plan(bench)), "utf-8")
    result = run_core("manual", box, "--plan", str(plan_file))
    assert result.returncode == 2
    assert "plan" in result.stderr
    result = run_core("manual", bench, "--plan", str(plan_file), "--set", "width=8000")
    assert result.returncode == 2
    assert "made for another Width" in result.stderr


@pytest.mark.parametrize("text", ["", "{}", "[]", '{"outcome":"found","parameters":{}}'])
def test_broken_plans_are_refused(text, tmp_path):
    bench = next(path for path in SAMPLES if path.stem == "bench").read_text("utf-8")
    plan_file = tmp_path / "plan.json"
    plan_file.write_text(text, "utf-8")
    assert run_core("manual", bench, "--plan", str(plan_file)).returncode == 2
