#!/usr/bin/env python3
"""A stand-in for the update service on the PC (D336, tools/update-online-http-test.sh): serves a folder over plain HTTP on
127.0.0.1, with ranges (206) as the service answers them, a 404 for anything missing, and one way to fail on purpose:
a file `.cut` in the folder holding "K N" lets K ranged answers through whole, then makes the next stop after N bytes
of its body and close, as a connection that drops does (and the file is then taken away). Only GET.

  range-server.py ROOT PORT [ADDRESS]   ADDRESS 127.0.0.1 if not given; a player's trial needs one it can reach
"""
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import re, sys

ROOT = Path(sys.argv[1]).resolve()


class Handler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, fmt, *args):
        sys.stderr.write('range-server: ' + (fmt % args) + '\n')

    def do_GET(self):
        path = (ROOT / self.path.split('?', 1)[0].lstrip('/')).resolve()
        if ROOT not in path.parents or not path.is_file():
            body = b'Not here.\n'
            self.send_response(404)
            self.send_header('Content-Type', 'text/plain')
            self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return
        data = path.read_bytes()
        asked = re.fullmatch(r'bytes=(\d+)-(\d*)', self.headers.get('Range', ''))
        if not asked:
            self.send_response(200)
            self.send_header('Content-Length', str(len(data)))
            self.end_headers()
            self.wfile.write(data)
            return
        first = int(asked.group(1))
        last = min(int(asked.group(2)) if asked.group(2) else len(data) - 1, len(data) - 1)
        if first >= len(data):
            self.send_response(416)
            self.send_header('Content-Range', f'bytes */{len(data)}')
            self.send_header('Content-Length', '0')
            self.end_headers()
            return
        part = data[first:last + 1]
        self.send_response(206)
        self.send_header('Content-Range', f'bytes {first}-{last}/{len(data)}')
        self.send_header('Content-Length', str(len(part)))
        self.end_headers()
        cut = ROOT / '.cut'
        if cut.exists():
            k, n = (int(x) for x in cut.read_text().split())
            if k > 0:
                cut.write_text(f'{k - 1} {n}')
            else:
                cut.unlink()
                self.wfile.write(part[:n])
                self.wfile.flush()
                self.close_connection = True
                return
        self.wfile.write(part)


ThreadingHTTPServer((sys.argv[3] if len(sys.argv) > 3 else '127.0.0.1', int(sys.argv[2])), Handler).serve_forever()
