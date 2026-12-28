"""From a design to a manual. A manual is only drawn for a plan that the checker has accepted."""

import json
import os
import subprocess
import sys
import tempfile
from collections.abc import Mapping, Sequence
from dataclasses import dataclass, field
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
SAMPLES = ROOT / "samples"

BAD_DESIGN = 3
PLANNED = (0, 4, 5)  # found, impossible, gave up


class PipelineError(Exception):
    """Hexkey itself failed. The design is not to blame."""


@dataclass
class Result:
    """What came out. `status` is bad-design, impossible, gave-up, rejected or found."""

    status: str
    problems: list[str] = field(default_factory=list)
    scene: dict[str, Any] | None = None
    plan: dict[str, Any] | None = None
    pages: list[str] | None = None
    pdf: bytes | None = None


def core_program() -> Path:
    path = Path(os.environ.get("HEXKEY_BUILD", ROOT / "build")) / "hexkey-core"
    if not path.is_file():
        raise PipelineError(f"{path} does not exist. Run scripts/build.sh first.")
    return path


@dataclass
class Pipeline:
    """Runs each program in its own process, with a limit on its time."""

    search_ms: int = 10_000
    patience: float = 30.0

    def _run(self, command: Sequence[str | Path], good: Sequence[int]) -> tuple[int, bytes, str]:
        try:
            done = subprocess.run(
                command, capture_output=True, timeout=self.patience, cwd=ROOT, check=False
            )
        except subprocess.TimeoutExpired as error:
            raise PipelineError("The work took too long and was stopped.") from error
        errors = done.stderr.decode("utf-8", "replace").strip()
        if done.returncode not in good:
            raise PipelineError(errors or f"a program ended with status {done.returncode}")
        return done.returncode, done.stdout, errors

    def make(
        self, design: str, settings: Mapping[str, int], *, pages: bool = False, pdf: bool = False
    ) -> Result:
        core = core_program()
        with tempfile.TemporaryDirectory(prefix="hexkey-") as folder:
            design_file = Path(folder, "design.json")
            design_file.write_text(design, "utf-8")
            sets = [part for name, size in settings.items() for part in ("--set", f"{name}={size}")]

            code, output, errors = self._run(
                [core, "scene", design_file, *sets], good=(0, BAD_DESIGN)
            )
            if code == BAD_DESIGN:
                return Result("bad-design", errors.splitlines())
            scene = json.loads(output)

            plan_file = Path(folder, "plan.json")
            limit = ["--time-limit", str(self.search_ms)]
            _, output, _ = self._run([core, "plan", design_file, *sets, *limit], good=PLANNED)
            plan_file.write_bytes(output)
            plan = json.loads(output)

            code, output, _ = self._run(
                [sys.executable, "-m", "checker", design_file, plan_file], good=(0, 1)
            )
            if code != 0:
                return Result("rejected", output.decode("utf-8").splitlines(), scene, plan)
            result = Result(plan["outcome"], scene=scene, plan=plan)
            if result.status != "found":
                return result

            draw = [core, "manual", design_file, *sets, "--plan", plan_file]
            if pages:
                result.pages = json.loads(self._run([*draw, "--svg", "yes"], good=(0,))[1])
            if pdf:
                result.pdf = self._run(draw, good=(0,))[1]
            return result


def samples() -> list[dict[str, str]]:
    """The sample designs, simplest first."""
    order = ["bookcase", "storage-box", "cube-shelf", "bench", "dowelled-table"]
    names = [path.stem for path in SAMPLES.glob("*.json")]
    names.sort(key=lambda name: (order.index(name) if name in order else len(order), name))
    result = []
    for name in names:
        document = json.loads(sample(name))
        result.append(
            {"id": name, "name": document["name"], "description": document["description"]}
        )
    return result


def sample(name: str) -> str:
    known = {path.stem: path for path in SAMPLES.glob("*.json")}
    return known[name].read_text("utf-8")
