"""python -m checker DESIGN PLAN: replay a plan and say whether it works."""

import json
import sys
from pathlib import Path

from checker.replay import check_plan


def main() -> int:
    if len(sys.argv) != 3:
        print("usage: python -m checker DESIGN PLAN", file=sys.stderr)
        return 2
    document, plan = (json.loads(Path(name).read_text("utf-8")) for name in sys.argv[1:])
    problems = check_plan(document, plan)
    for problem in problems:
        print(problem)
    if not problems:
        print(f"checked: {plan['outcome']}, {len(plan['steps'])} steps")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
