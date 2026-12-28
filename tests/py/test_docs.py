import json
import re

from conftest import ROOT

from checker.replay import check_plan


def test_the_example_in_the_documentation_works(make_plan):
    text = (ROOT / "docs" / "design-format.md").read_text("utf-8")
    example = re.search(r"```json\n(.*?)```", text, re.DOTALL)[1]
    plan = make_plan(example)
    assert plan["outcome"] == "found"
    assert check_plan(json.loads(example), plan) == []
