"""Run the curl::easy HTTP smoke test against temporary loopback servers."""

from __future__ import annotations

import base64
import gzip
import os
import ssl
import subprocess
import sys
import tempfile
import threading
import time
from collections.abc import Iterator
from contextlib import contextmanager
from http.client import HTTPMessage, parse_headers
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


class Handler(BaseHTTPRequestHandler):
    """Report the received HTTP request and serve deterministic test responses."""

    protocol_version = "HTTP/1.1"

    def setup(self) -> None:
        self.request.settimeout(6)
        super().setup()

    def log_message(self, format: str, *args: object) -> None:
        """Keep successful fixture requests out of CTest output."""

    def read_body(self) -> tuple[bytes, HTTPMessage]:
        if self.headers.get("Transfer-Encoding") != "chunked":
            length = int(self.headers.get("Content-Length", "0"))
            return self.rfile.read(length), HTTPMessage()

        body = bytearray()
        while True:
            size = int(self.rfile.readline().split(b";", 1)[0], 16)
            if size == 0:
                return bytes(body), parse_headers(self.rfile)
            body.extend(self.rfile.read(size))
            self.rfile.read(2)

    def respond(
        self,
        body: bytes,
        status: int = 200,
        headers: tuple[tuple[str, str], ...] = (),
        *,
        keep_alive: bool = False,
    ) -> None:
        self.send_response(status)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Connection", "keep-alive" if keep_alive else "close")
        self.send_header("X-Response", "fixture")
        for name, value in headers:
            self.send_header(name, value)
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def handle(self) -> None:
        try:
            super().handle()
        except (BrokenPipeError, ConnectionResetError):
            # Negative-path tests intentionally abort connections.
            pass

    def handle_request(self) -> None:
        body, trailers = self.read_body()
        if self.path.startswith("http://"):
            self.respond(b"proxied")
        elif self.path == "/probe":
            metadata = "|".join(
                (
                    self.command,
                    self.headers.get("X-Test", ""),
                    self.headers.get("User-Agent", ""),
                )
            )
            self.respond(
                metadata.encode("ascii") + b"|" + body,
                headers=(("Content-Type", "application/octet-stream"),),
            )
        elif self.path in ("/redirect", "/redirect-get"):
            status = 307 if self.path == "/redirect" else 302
            self.respond(b"", status, (("Location", "/probe"),))
        elif self.path == "/gzip":
            if "gzip" in self.headers.get("Accept-Encoding", ""):
                self.respond(
                    gzip.compress(b"compressed payload"),
                    headers=(("Content-Encoding", "gzip"),),
                )
            else:
                self.respond(b"identity payload")
        elif self.path == "/auth":
            credentials = base64.b64encode(b"user:test-secret").decode("ascii")
            if self.headers.get("Authorization") == f"Basic {credentials}":
                self.respond(b"authorized")
            else:
                self.respond(
                    b"denied", 401, (("WWW-Authenticate", 'Basic realm="test"'),)
                )
        elif self.path == "/slow":
            time.sleep(3)
            self.respond(b"slow payload")
        elif self.path == "/empty":
            self.respond(b"")
        elif self.path == "/trailer":
            checksum = trailers.get("X-Checksum", "").encode("ascii")
            self.respond(checksum + b"|" + body)
        elif self.path == "/keep-alive":
            self.respond(b"cached socket", keep_alive=True)
        elif self.path == "/tls" and isinstance(self.connection, ssl.SSLSocket):
            self.respond(
                b"client-cert" if self.connection.getpeercert() else b"no-client-cert"
            )
        else:
            self.respond(b"not found", 404)

    do_GET = do_HEAD = do_POST = do_PUT = do_PATCH = handle_request

    def do_CONNECT(self) -> None:
        """Reject a proxy tunnel without connecting to the requested host."""
        self.respond(b"", 403)


@contextmanager
def serve(tls: ssl.SSLContext | None = None) -> Iterator[str]:
    """Start a server bound to a private loopback socket and yield its URL."""
    with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
        if tls is not None:
            server.socket = tls.wrap_socket(server.socket, server_side=True)
        worker = threading.Thread(
            target=server.serve_forever, kwargs={"poll_interval": 0.05}
        )
        worker.start()
        try:
            scheme = "https" if tls is not None else "http"
            yield f"{scheme}://127.0.0.1:{server.server_port}"
        finally:
            server.shutdown()
            worker.join()


def create_certificates(openssl: str, directory: Path) -> ssl.SSLContext:
    """Create a temporary CA and server/client credentials for the test."""

    def run(*arguments: str) -> None:
        subprocess.run(
            [openssl, *arguments],
            cwd=directory,
            check=True,
            timeout=15,
            capture_output=True,
        )

    run(
        "req",
        "-new",
        "-x509",
        "-nodes",
        "-newkey",
        "rsa:2048",
        "-days",
        "1",
        "-subj",
        "/CN=zpp test CA",
        "-addext",
        "basicConstraints=critical,CA:TRUE",
        "-keyout",
        "ca.key",
        "-out",
        "ca.pem",
    )
    for name, extensions in (
        ("server", "extendedKeyUsage=serverAuth\nsubjectAltName=IP:127.0.0.1\n"),
        ("client", "extendedKeyUsage=clientAuth\n"),
    ):
        extension_file = f"{name}.ext"
        (directory / extension_file).write_text(extensions, encoding="ascii")
        run(
            "req",
            "-new",
            "-nodes",
            "-newkey",
            "rsa:2048",
            "-subj",
            f"/CN=zpp test {name}",
            "-keyout",
            f"{name}.key",
            "-out",
            f"{name}.csr",
        )
        run(
            "x509",
            "-req",
            "-days",
            "1",
            "-in",
            f"{name}.csr",
            "-CA",
            "ca.pem",
            "-CAkey",
            "ca.key",
            "-CAcreateserial",
            "-extfile",
            extension_file,
            "-out",
            f"{name}.pem",
        )

    tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    tls.load_cert_chain(directory / "server.pem", directory / "server.key")
    tls.load_verify_locations(directory / "ca.pem")
    tls.verify_mode = ssl.CERT_OPTIONAL
    return tls


def main(executable: str, openssl: str) -> None:
    """Run the smoke test with a controlled proxy environment."""
    with tempfile.TemporaryDirectory(prefix="zpp-curl-http-") as temporary:
        directory = Path(temporary)
        tls = create_certificates(openssl, directory)
        with serve() as http, serve() as proxy, serve(tls) as https:
            environment = {
                name: value
                for name, value in os.environ.items()
                if name.lower()
                not in {"http_proxy", "https_proxy", "all_proxy", "no_proxy"}
            }
            subprocess.run(
                [executable, http], env=environment, check=True, timeout=10
            )
            environment["http_proxy"] = proxy
            subprocess.run(
                [
                    executable,
                    http,
                    proxy,
                    f"{https}/tls",
                    str(directory / "ca.pem"),
                    str(directory / "client.pem"),
                    str(directory / "client.key"),
                ],
                env=environment,
                check=True,
                timeout=25,
            )


if __name__ == "__main__":
    try:
        main(*sys.argv[1:])
    except subprocess.CalledProcessError as error:
        if error.stderr:
            sys.stderr.buffer.write(error.stderr)
        raise SystemExit(error.returncode) from error
