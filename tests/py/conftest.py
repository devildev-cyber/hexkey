import json
import os
import subprocess
from collections.abc import Callable
from pathlib import Path
from typing import Any

import pytest

ROOT = Path(__file__).resolve().parents[2]
BUILD = Path(os.environ.get("HEXKEY_BUILD", ROOT / "build"))
SAMPLES = sorted((ROOT / "samples").glob("*.json"))


def pytest_addoption(parser: pytest.Parser) -> None:
    parser.addoption("--random-seed", type=int, default=1, help="seed for the random designs")
    parser.addoption("--rounds", type=int, default=300, help="how many random designs to compare")


def run_core(command: str, design: str, *options: str) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [str(BUILD / "hexkey-core"), command, "-", *options],
        input=design,
        capture_output=True,
        text=True,
        timeout=60,
    )


@pytest.fixture
def make_plan() -> Callable[..., dict[str, Any]]:
    def plan(design: str, *options: str) -> dict[str, Any]:
        result = run_core("plan", design, *options)
        assert result.returncode in (0, 4, 5), result.stderr
        return json.loads(result.stdout)

    return plan
