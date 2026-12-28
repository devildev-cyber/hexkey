"""The local web server. It answers this computer only, and only its own web page."""

import json
import re
import threading
from http import HTTPStatus
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any
from urllib.parse import unquote, urlsplit

from server.pipeline import ROOT, Pipeline, PipelineError, sample, samples

WEB = ROOT / "web" / "dist"
MAX_BODY = 1_500_000
TYPES = {
    ".html": "text/html; charset=utf-8",
    ".js": "text/javascript; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".svg": "image/svg+xml",
    ".json": "application/json",
}
POLICY = (
    "default-src 'self'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; "
    "frame-ancestors 'none'; base-uri 'none'; form-action 'none'"
)


class Refused(Exception):
    def __init__(self, status: HTTPStatus, message: str) -> None:
        super().__init__(message)
        self.status = status


class Server(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, port: int, pipeline: Pipeline, web: Path = WEB) -> None:
        super().__init__(("127.0.0.1", port), Handler)
        self.pipeline = pipeline
        self.web = web.resolve()
        # Moving a slider starts many requests. Two at a time keep the computer usable.
        self.places = threading.BoundedSemaphore(2)

    @property
    def url(self) -> str:
        return f"http://127.0.0.1:{self.server_port}/"


class Handler(BaseHTTPRequestHandler):
    server: Server
    server_version = "Hexkey"
    sys_version = ""
    timeout = 30

    def do_GET(self) -> None:
        self._answer(self._get)

    def do_POST(self) -> None:
        self._answer(self._post)

    def log_message(self, format: str, *args: Any) -> None:
        pass  # Designs are private, and nothing about them needs to end up in a terminal.

    def _answer(self, handle: Any) -> None:
        try:
            self._check_origin()
            handle(unquote(urlsplit(self.path).path))
        except Refused as refusal:
            self._send_json({"error": str(refusal)}, refusal.status)
        except PipelineError as error:
            self._send_json({"error": str(error)}, HTTPStatus.INTERNAL_SERVER_ERROR)
        except (BrokenPipeError, ConnectionResetError, TimeoutError):
            self.close_connection = True

    def _check_origin(self) -> None:
        """Other web sites must not reach this server through the visitor's browser."""
        port = self.server.server_port
        hosts = {f"127.0.0.1:{port}", f"localhost:{port}"}
        origin = self.headers.get("Origin")
        if self.headers.get("Host") not in hosts:
            raise Refused(HTTPStatus.FORBIDDEN, "unknown host")
        if origin is not None and origin not in {f"http://{host}" for host in hosts}:
            raise Refused(HTTPStatus.FORBIDDEN, "requests from other sites are not allowed")

    def _get(self, path: str) -> None:
        if path == "/api/samples":
            self._send_json(samples())
        elif match := re.fullmatch(r"/api/samples/([a-z0-9-]+)", path):
            try:
                text = sample(match[1])
            except KeyError:
                raise Refused(HTTPStatus.NOT_FOUND, "there is no such sample") from None
            self._send(text.encode(), TYPES[".json"])
        elif path.startswith("/api/"):
            raise Refused(HTTPStatus.NOT_FOUND, "not found")
        else:
            self._send_file(path)

    def _send_file(self, path: str) -> None:
        file = (self.server.web / (path.lstrip("/") or "index.html")).resolve()
        if not file.is_relative_to(self.server.web) or not file.is_file():
            if path == "/":
                raise Refused(
                    HTTPStatus.NOT_FOUND, "The web app is not built yet. Run scripts/build.sh."
                )
            raise Refused(HTTPStatus.NOT_FOUND, "not found")
        self._send(file.read_bytes(), TYPES.get(file.suffix, "application/octet-stream"))

    def _post(self, path: str) -> None:
        if path not in ("/api/manual", "/api/pdf"):
            raise Refused(HTTPStatus.NOT_FOUND, "not found")
        design, settings = self._read_request()
        if not self.server.places.acquire(timeout=20):
            raise Refused(HTTPStatus.SERVICE_UNAVAILABLE, "Hexkey is busy. Try again in a moment.")
        try:
            wants_pdf = path == "/api/pdf"
            result = self.server.pipeline.make(design, settings, pages=not wants_pdf, pdf=wants_pdf)
        finally:
            self.server.places.release()
        if not wants_pdf:
            self._send_json(
                {
                    "status": result.status,
                    "problems": result.problems,
                    "scene": result.scene,
                    "plan": result.plan,
                    "pages": result.pages,
                }
            )
        elif result.pdf is None:
            raise Refused(HTTPStatus.CONFLICT, "there is no manual for this design")
        else:
            self._send(result.pdf, "application/pdf")

    def _read_request(self) -> tuple[str, dict[str, int]]:
        # A page of another site can send a form, but not this type, without asking first.
        if self.headers.get_content_type() != "application/json":
            raise Refused(HTTPStatus.UNSUPPORTED_MEDIA_TYPE, "send JSON")
        try:
            length = int(self.headers.get("Content-Length", ""))
        except ValueError:
            raise Refused(HTTPStatus.LENGTH_REQUIRED, "the length is missing") from None
        if not 0 < length <= MAX_BODY:
            self.close_connection = True
            raise Refused(HTTPStatus.REQUEST_ENTITY_TOO_LARGE, "the design is too large")
        try:
            body = json.loads(self.rfile.read(length))
            design, settings = body["design"], body["settings"]
            if not isinstance(design, str) or not isinstance(settings, dict):
                raise TypeError
            for name, size in settings.items():
                if not re.fullmatch(r"[a-z][a-z0-9_]{0,39}", name) or type(size) is not int:
                    raise TypeError
                if not 0 <= size <= 10**6:
                    raise TypeError
        except (ValueError, KeyError, TypeError, RecursionError):
            raise Refused(HTTPStatus.BAD_REQUEST, "the request is not understood") from None
        return design, settings

    def _send_json(self, content: Any, status: HTTPStatus = HTTPStatus.OK) -> None:
        self._send(json.dumps(content, ensure_ascii=False).encode(), TYPES[".json"], status)

    def _send(self, body: bytes, kind: str, status: HTTPStatus = HTTPStatus.OK) -> None:
        self.send_response(status)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-cache")
        self.send_header("Content-Security-Policy", POLICY)
        self.send_header("X-Content-Type-Options", "nosniff")
        self.send_header("Referrer-Policy", "no-referrer")
        self.end_headers()
        self.wfile.write(body)
