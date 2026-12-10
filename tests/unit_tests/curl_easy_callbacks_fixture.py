"""Run native curl callback scenarios against temporary loopback servers."""

from __future__ import annotations

import socket
import socketserver
import subprocess
import sys
import tempfile
import threading
from collections.abc import Iterator
from contextlib import ExitStack, contextmanager
from pathlib import Path

from curl_easy_http_fixture import create_certificates, serve


class WildcardFTP(socketserver.StreamRequestHandler):
    """Serve passive-mode directory listings and file retrieval."""

    def handle(self) -> None:
        self.request.settimeout(5)
        self.wfile.write(b"220 Wildcard fixture\r\n")
        files = {
            "ignored.log": b"ignore",
            "skipped.txt": b"skip",
            "wanted.txt": b"wanted",
        }
        with ExitStack() as sockets:
            listener = None
            for line in self.rfile:
                command, _, argument = line.decode("ascii").strip().partition(" ")
                if command == "USER":
                    reply = "331 Send password"
                elif command == "PASS":
                    reply = "230 Logged in"
                elif command == "PWD":
                    reply = '257 "/" is current directory'
                elif command in {"TYPE", "CWD"}:
                    reply = "200 OK"
                elif command == "EPSV":
                    sockets.close()
                    listener = sockets.enter_context(socket.socket())
                    listener.settimeout(5)
                    listener.bind(("127.0.0.1", 0))
                    listener.listen(1)
                    reply = f"229 Entering Extended Passive Mode (|||{listener.getsockname()[1]}|)"
                elif command == "SIZE" and argument in files:
                    reply = f"213 {len(files[argument])}"
                elif command == "RETR" and argument not in files:
                    reply = "550 Missing fixture file"
                elif command in {"LIST", "RETR"} and listener is not None:
                    if command == "LIST":
                        data = "".join(
                            f"-rw-r--r-- 1 user group {len(content)} Jan 01 2024 {name}\r\n"
                            for name, content in files.items()
                        ).encode("ascii")
                    else:
                        data = files[argument]
                    self.wfile.write(b"150 Opening data connection\r\n")
                    stream, _ = listener.accept()
                    with stream:
                        stream.settimeout(5)
                        stream.sendall(data)
                    reply = "226 Transfer complete"
                elif command == "QUIT":
                    self.wfile.write(b"221 Goodbye\r\n")
                    return
                else:
                    reply = "500 Unexpected fixture command"
                self.wfile.write(f"{reply}\r\n".encode("ascii"))


class InterleavedRTSP(socketserver.StreamRequestHandler):
    """Reply to SETUP and PLAY, then send one RTP packet on the RTSP socket."""

    def handle(self) -> None:
        self.request.settimeout(5)
        for line in self.rfile:
            method = line.split(b" ", 1)[0]
            headers = {}
            for header in self.rfile:
                if header == b"\r\n":
                    break
                name, value = header.split(b":", 1)
                headers[name.lower()] = value.strip()
            response = b"RTSP/1.0 200 OK\r\nCSeq: " + headers[b"cseq"] + b"\r\n"
            response += b"Session: callback-test\r\n"
            if method == b"SETUP":
                response += b"Transport: " + headers[b"transport"] + b"\r\n"
            self.wfile.write(response + b"\r\n")
            if method == b"PLAY":
                packet = b"\x80\x60\x00\x01\x00\x00\x00\x01\x00\x00\x00\x01rtp"
                self.wfile.write(b"$\x00" + len(packet).to_bytes(2, "big") + packet)


@contextmanager
def serve_protocol(
    scheme: str, handler: type[socketserver.StreamRequestHandler]
) -> Iterator[str]:
    """Run an isolated TCP fixture on a kernel-assigned loopback port."""
    with socketserver.ThreadingTCPServer(("127.0.0.1", 0), handler) as server:
        worker = threading.Thread(
            target=server.serve_forever, kwargs={"poll_interval": 0.05}
        )
        worker.start()
        try:
            yield f"{scheme}://127.0.0.1:{server.server_address[1]}"
        finally:
            server.shutdown()
            worker.join()


def main(executable: str, openssl: str) -> None:
    """Run the native callback checks using temporary listener and key material."""
    with tempfile.TemporaryDirectory(prefix="zpp-curl-native-") as temporary:
        directory = Path(temporary)
        tls = create_certificates(openssl, directory)
        with ExitStack() as servers:
            http = servers.enter_context(serve())
            https = servers.enter_context(serve(tls))
            ftp = servers.enter_context(serve_protocol("ftp", WildcardFTP))
            rtsp = servers.enter_context(serve_protocol("rtsp", InterleavedRTSP))
            subprocess.run(
                [
                    executable,
                    http,
                    https,
                    str(directory / "ca.pem"),
                    ftp,
                    rtsp,
                ],
                check=True,
                timeout=30,
            )


if __name__ == "__main__":
    try:
        main(*sys.argv[1:])
    except subprocess.CalledProcessError as error:
        raise SystemExit(error.returncode) from error
