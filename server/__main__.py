"""hexkey: make a manual from the command line, or start the web app."""

import argparse
import sys
import webbrowser
from pathlib import Path

from server.app import Server
from server.pipeline import Pipeline, PipelineError


def setting(text: str) -> tuple[str, int]:
    name, _, size = text.partition("=")
    if not name or not size.isdecimal():
        raise argparse.ArgumentTypeError("write NAME=SIZE, with the size in tenths of a millimetre")
    return name, int(size)


def serve(options: argparse.Namespace) -> int:
    with Server(options.port, Pipeline()) as server:
        print(f"Hexkey runs at {server.url}  (Ctrl+C stops it)", flush=True)
        if not options.no_browser:
            webbrowser.open(server.url)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            print()
    return 0


def manual(options: argparse.Namespace) -> int:
    text = options.design.read_text("utf-8")
    result = Pipeline().make(text, dict(options.set), pdf=True)
    for problem in result.problems:
        print(problem, file=sys.stderr)
    if result.pdf is None:
        if result.status == "rejected":
            print("The checker rejected this plan, so no manual was written.", file=sys.stderr)
        elif result.plan is not None:
            print(result.plan["message"], file=sys.stderr)
        return 1
    output = options.output or Path(options.design.stem + ".pdf")
    output.write_bytes(result.pdf)
    print(f"{result.plan['message']} The checker replayed all {len(result.plan['steps'])} steps.")
    print(f"Wrote {output}")
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(prog="hexkey", description=__doc__)
    commands = parser.add_subparsers(required=True, metavar="COMMAND")
    web = commands.add_parser("serve", help="start the web app on this computer")
    web.add_argument("--port", type=int, default=8707, help="0 picks a free port (default: 8707)")
    web.add_argument("--no-browser", action="store_true", help="do not open a browser window")
    web.set_defaults(run=serve)
    draw = commands.add_parser("manual", help="write the manual of a design as PDF")
    draw.add_argument("design", type=Path)
    draw.add_argument("--set", type=setting, action="append", default=[], metavar="NAME=SIZE")
    draw.add_argument("--output", type=Path, help="default: the name of the design, with .pdf")
    draw.set_defaults(run=manual)
    options = parser.parse_args()
    try:
        return options.run(options)
    except (PipelineError, OSError, UnicodeDecodeError) as error:
        print(f"hexkey: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
