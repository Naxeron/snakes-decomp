#!/usr/bin/env python3
"""
Lightweight local static server for Snakes HD Web Edition.

Usage:
  python3 port/web/serve.py [--port 8080] [--dir port/build-web/dist] [--dev-assets apps/6r45_1]

Serves the clean-room static bundle from port/build-web/dist/ with proper .wasm/.mjs
MIME types. When --dev-assets points to a local game folder (never bundled into dist/),
exposes /__dev_assets__/manifest.json so the launcher offers a one-click dev load button.
"""

from __future__ import annotations

import argparse
import functools
import http.server
import json
import mimetypes
import os
import pathlib
import socketserver
import urllib.parse


class ReusableTCPServer(socketserver.ThreadingTCPServer):
    allow_reuse_address = True


class SnakesWebHandler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {
        **http.server.SimpleHTTPRequestHandler.extensions_map,
        ".wasm": "application/wasm",
        ".mjs": "application/javascript; charset=utf-8",
        ".js": "application/javascript; charset=utf-8",
        ".css": "text/css; charset=utf-8",
        ".ttf": "font/ttf",
        ".json": "application/json; charset=utf-8",
    }

    def __init__(self, *args, directory: str, dev_assets_dir: pathlib.Path | None = None, **kwargs):
        self.dev_assets_dir = dev_assets_dir
        super().__init__(*args, directory=directory, **kwargs)

    def end_headers(self) -> None:
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()

    def do_GET(self) -> None:
        parsed = urllib.parse.urlsplit(self.path)
        if self.dev_assets_dir and parsed.path.startswith("/__dev_assets__/"):
            self._serve_dev_asset(parsed.path[len("/__dev_assets__/"):])
            return
        super().do_GET()

    def _serve_dev_asset(self, rel: str) -> None:
        assert self.dev_assets_dir is not None
        if rel == "manifest.json":
            files = sorted(
                p.name
                for p in self.dev_assets_dir.iterdir()
                if p.is_file()
                and p.stat().st_size > 0
                and p.name.lower() not in ("sno.bin", "sts.bin")
            )
            body = json.dumps({"files": files}).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return

        name = os.path.basename(urllib.parse.unquote(rel))
        target = (self.dev_assets_dir / name).resolve()
        root = self.dev_assets_dir.resolve()
        if not str(target).startswith(str(root) + os.sep) or not target.is_file():
            self.send_error(404, "Not found")
            return

        data = target.read_bytes()
        ctype = mimetypes.guess_type(target.name)[0] or "application/octet-stream"
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


def main() -> None:
    repo_root = pathlib.Path(__file__).resolve().parents[2]
    default_dist = repo_root / "port" / "build-web" / "dist"
    default_assets = repo_root / "apps" / "6r45_1"

    parser = argparse.ArgumentParser(description="Serve Snakes HD Web Edition locally")
    parser.add_argument("--host", default="127.0.0.1", help="Bind address (default: 127.0.0.1)")
    parser.add_argument("--port", type=int, default=8080, help="HTTP port (default: 8080)")
    parser.add_argument("--dir", type=pathlib.Path, default=default_dist, help="Web dist directory")
    parser.add_argument(
        "--dev-assets",
        type=pathlib.Path,
        default=default_assets if default_assets.is_dir() else None,
        help="Optional local game files folder for one-click dev loading",
    )
    parser.add_argument(
        "--no-dev-assets",
        action="store_true",
        help="Disable /__dev_assets__/ endpoint (emulate clean-room production host)",
    )
    args = parser.parse_args()

    if not args.dir.is_dir():
        raise SystemExit(
            f"Web bundle not found at {args.dir}. Build it first with: bash port/web/build.sh"
        )

    dev_dir = None if args.no_dev_assets else (args.dev_assets if args.dev_assets and args.dev_assets.is_dir() else None)
    handler = functools.partial(SnakesWebHandler, directory=str(args.dir), dev_assets_dir=dev_dir)

    with ReusableTCPServer((args.host, args.port), handler) as httpd:
        print(f"Snakes HD Web serving {args.dir}")
        print(f"Open: http://{args.host}:{args.port}/")
        if dev_dir:
            print(f"Dev assets enabled from: {dev_dir}")
        try:
            httpd.serve_forever()
        except KeyboardInterrupt:
            print("\nStopped.")


if __name__ == "__main__":
    main()
