import http.client
import json
import re
import subprocess
import threading
from collections.abc import Iterator
from contextlib import contextmanager
from typing import Any

import pypdfium2
import pytest
from conftest import ROOT, SAMPLES

import server.pipeline as pipeline_module
from server.app import MAX_BODY, Server
from server.pipeline import Pipeline, PipelineError, sample

BOOKCASE = sample("bookcase")


@contextmanager
def running(pipeline: Pipeline, **options: Any) -> Iterator[Server]:
    with Server(0, pipeline, **options) as server:
        thread = threading.Thread(target=server.serve_forever)
        thread.start()
        try:
            yield server
        finally:
            server.shutdown()
            thread.join()


@pytest.fixture(scope="module")
def local() -> Iterator[Server]:
    with running(Pipeline()) as server:
        yield server


def ask(
    server: Server, method: str, path: str, body: Any = None, **headers: str
) -> tuple[int, http.client.HTTPMessage, bytes]:
    connection = http.client.HTTPConnection("127.0.0.1", server.server_port, timeout=60)
    sent = {name.replace("_", "-"): value for name, value in headers.items()}
    if body is not None:
        sent.setdefault("Content-Type", "application/json")
        body = body if isinstance(body, bytes) else json.dumps(body).encode()
    connection.request(method, path, body, sent)
    answer = connection.getresponse()
    result = answer.status, answer.headers, answer.read()
    connection.close()
    return result


def make(server: Server, design: str, **settings: int) -> dict[str, Any]:
    status, _, body = ask(server, "POST", "/api/manual", {"design": design, "settings": settings})
    assert status == 200, body
    return json.loads(body)


def test_it_listens_on_this_computer_only(local: Server):
    assert local.server_address[0] == "127.0.0.1"


def test_all_samples_are_offered(local: Server):
    status, _, body = ask(local, "GET", "/api/samples")
    assert status == 200
    names = [entry["id"] for entry in json.loads(body)]
    assert sorted(names) == [path.stem for path in SAMPLES]
    for name in names:
        assert ask(local, "GET", f"/api/samples/{name}")[2].decode() == sample(name)


def test_a_new_width_gives_a_new_manual(local: Server):
    before = make(local, BOOKCASE)
    after = make(local, BOOKCASE, width=6000)
    assert before["status"] == after["status"] == "found"
    assert "800 × 280 × 1800 mm" in before["pages"][0]
    assert "600 × 280 × 1800 mm" in after["pages"][0]
    assert "564 × 266 × 18 mm" in after["pages"][1]
    assert after["plan"]["parameters"]["width"] == 6000
    assert after["plan"]["proven_best"] is True


def test_the_pdf_has_the_same_sizes(local: Server):
    status, headers, body = ask(
        local, "POST", "/api/pdf", {"design": BOOKCASE, "settings": {"width": 6000}}
    )
    assert status == 200
    assert headers["Content-Type"] == "application/pdf"
    text = pypdfium2.PdfDocument(body)[0].get_textpage().get_text_bounded()
    assert "600 × 280 × 1800 mm" in text


def test_impossible_and_broken_designs_have_no_manual(local: Server):
    table = sample("dowelled-table")
    result = make(local, table)
    assert result["status"] == "impossible"
    assert result["pages"] is None
    assert len(result["plan"]["locked"]) == 8
    assert ask(local, "POST", "/api/pdf", {"design": table, "settings": {}})[0] == 409

    result = make(local, BOOKCASE, width=6001)
    assert result["status"] == "bad-design"
    assert result["scene"] is None
    assert "width" in result["problems"][0].lower()
    assert make(local, "not json")["status"] == "bad-design"


def test_giving_up_is_not_called_impossible():
    with running(Pipeline(search_ms=0)) as server:
        result = make(server, BOOKCASE)
        assert result["status"] in ("found", "gave-up")
        if result["status"] == "found":
            assert result["plan"]["proven_best"] is False
            assert "not" in result["plan"]["message"]


def test_a_plan_that_the_checker_rejects_is_not_drawn(monkeypatch, tmp_path):
    """Put a planner in between that swaps the first and the last part."""
    real = pipeline_module.core_program()
    fake = tmp_path / "hexkey-core"
    fake.write_text(
        f"""#!/usr/bin/env python3
import json, subprocess, sys
done = subprocess.run([{str(real)!r}, *sys.argv[1:]], capture_output=True)
if sys.argv[1] == "manual":
    sys.exit("the drawing program must not be started")
output = done.stdout
if sys.argv[1] == "plan":
    plan = json.loads(output)
    first, last = plan["steps"][0], plan["steps"][-1]
    first["panel"], last["panel"] = last["panel"], first["panel"]
    output = json.dumps(plan).encode()
sys.stdout.buffer.write(output)
sys.exit(done.returncode)
""",
        "utf-8",
    )
    fake.chmod(0o755)
    monkeypatch.setenv("HEXKEY_BUILD", str(tmp_path))
    result = Pipeline().make(BOOKCASE, {}, pages=True, pdf=True)
    assert result.status == "rejected"
    assert result.problems
    assert result.pages is None and result.pdf is None


def test_work_that_takes_too_long_is_stopped(monkeypatch, tmp_path):
    slow = tmp_path / "hexkey-core"
    slow.write_text("#!/bin/sh\nexec sleep 20\n", "utf-8")
    slow.chmod(0o755)
    monkeypatch.setenv("HEXKEY_BUILD", str(tmp_path))
    with pytest.raises(PipelineError, match="too long"):
        Pipeline(patience=0.2).make(BOOKCASE, {})
    with running(Pipeline(patience=0.2)) as server:
        status, _, body = ask(server, "POST", "/api/manual", {"design": BOOKCASE, "settings": {}})
        assert status == 500
        assert "too long" in json.loads(body)["error"]


@pytest.mark.parametrize(
    "headers",
    [
        {"Host": "example.com"},
        {"Host": "127.0.0.1"},
        {"Origin": "https://example.com"},
        {"Origin": "null"},
    ],
)
def test_other_sites_are_refused(local: Server, headers: dict[str, str]):
    body = {"design": BOOKCASE, "settings": {}}
    assert ask(local, "POST", "/api/manual", body, **headers)[0] == 403
    assert ask(local, "GET", "/api/samples", **headers)[0] == 403


def test_forms_of_other_sites_are_refused(local: Server):
    body = json.dumps({"design": BOOKCASE, "settings": {}}).encode()
    assert ask(local, "POST", "/api/manual", body, Content_Type="text/plain")[0] == 415


@pytest.mark.parametrize(
    "body",
    [
        b"{",
        b"[" * 100_000,
        b"\xff\xfe",
        {},
        [],
        {"design": 1, "settings": {}},
        {"design": "", "settings": {"width": "8000"}},
        {"design": "", "settings": {"width": True}},
        {"design": "", "settings": {"width": -1}},
        {"design": "", "settings": {"--plan": 1}},
    ],
)
def test_requests_that_make_no_sense_are_refused(local: Server, body: Any):
    assert ask(local, "POST", "/api/manual", body)[0] == 400


def test_a_huge_request_is_refused_before_it_is_read(local: Server):
    status, _, _ = ask(local, "POST", "/api/manual", b"{}", Content_Length=str(MAX_BODY + 1))
    assert status == 413


@pytest.mark.parametrize(
    "path", ["/../server/app.py", "/%2e%2e/%2e%2e/README.md", "/..%2f..%2fREADME.md", "/none"]
)
def test_only_the_web_app_is_served(tmp_path, path: str):
    web = tmp_path / "web"
    web.mkdir()
    (web / "index.html").write_text("<p>hello</p>", "utf-8")
    (tmp_path / "secret").write_text("secret", "utf-8")
    with running(Pipeline(), web=web) as server:
        status, headers, body = ask(server, "GET", "/")
        assert (status, body) == (200, b"<p>hello</p>")
        assert "default-src 'self'" in headers["Content-Security-Policy"]
        assert ask(server, "GET", path)[0] == 404
        assert ask(server, "GET", "/../secret")[0] == 404


def hexkey(*arguments: str, cwd: Any) -> subprocess.CompletedProcess[str]:
    return subprocess.run(
        [ROOT / "hexkey", *arguments], cwd=cwd, capture_output=True, text=True, timeout=60
    )


def test_the_command_line_writes_a_manual(tmp_path):
    design = str(ROOT / "samples" / "bench.json")
    done = hexkey("manual", design, "--set", "width=12000", cwd=tmp_path)
    assert done.returncode == 0, done.stderr
    assert "The checker replayed all 5 steps." in done.stdout
    text = pypdfium2.PdfDocument(tmp_path / "bench.pdf")[0].get_textpage().get_text_bounded()
    assert re.search(r"1200 × \d+ × \d+ mm", text)


def test_the_command_line_says_why_there_is_no_manual(tmp_path):
    table = str(ROOT / "samples" / "dowelled-table.json")
    done = hexkey("manual", table, cwd=tmp_path)
    assert done.returncode == 1
    assert "lock each other" in done.stderr
    assert hexkey("manual", "missing.json", cwd=tmp_path).returncode == 1
    assert list(tmp_path.iterdir()) == []
