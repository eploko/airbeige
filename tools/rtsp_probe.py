#!/usr/bin/env python3
"""Replay macOS 27's captured AirPlay requests against a receiver and print the replies.

Sends the OPTIONS with Apple-Challenge and then the ANNOUNCE that macOS sent in
the session recorded in tests/vectors_macos27.h, on one connection, the way a
sender would. With --session it continues with macOS's SETUP, then RECORD, a
pause of a few seconds, macOS's FLUSH and TEARDOWN; --volume adds macOS's SET_PARAMETER for
-20 dB, which changes the receiver's system volume. No audio is sent.
Retries the connection for up to 30 s while the receiver starts. Where
something on the way accepts the connection before the receiver itself is
listening, retrying cannot tell; --wait N first sleeps N seconds instead.

Usage: rtsp_probe.py [--session [--volume]] [--wait N] <host> [port]
"""
import pathlib
import re
import socket
import sys
import time

VECTORS = pathlib.Path(__file__).resolve().parent.parent / "tests" / "vectors_macos27.h"


def c_string(name):
    """Reads a C string constant from the vectors header."""
    text = VECTORS.read_text()
    match = re.search(r"static const char " + name + r"\[\] =((?:\s*\"(?:[^\"\\]|\\.)*\")+);", text)
    if not match:
        sys.exit(f"{name} not found in {VECTORS}")
    parts = re.findall(r"\"((?:[^\"\\]|\\.)*)\"", match.group(1))
    return "".join(parts).replace("\\r", "\r").replace("\\n", "\n")


def read_reply(sock):
    data = b""
    while b"\r\n\r\n" not in data:
        chunk = sock.recv(4096)
        if not chunk:
            return data.decode("latin-1")
        data += chunk
    head, _, body = data.partition(b"\r\n\r\n")
    length = re.search(rb"Content-Length: (\d+)", head)
    want = int(length.group(1)) if length else 0
    while len(body) < want:
        body += sock.recv(4096)
    return (head + b"\r\n\r\n" + body).decode("latin-1")


def connect(host, port):
    deadline = time.time() + 30
    while True:
        try:
            return socket.create_connection((host, port), timeout=10)
        except OSError:
            if time.time() > deadline:
                raise
            time.sleep(1)


def main():
    args = sys.argv[1:]
    session = "--session" in args
    with_volume = "--volume" in args
    args = [a for a in args if a not in ("--session", "--volume")]
    if "--wait" in args:
        i = args.index("--wait")
        time.sleep(float(args[i + 1]))
        del args[i:i + 2]
    if len(args) not in (1, 2):
        sys.exit(__doc__)
    host, port = args[0], int(args[1]) if len(args) == 2 else 5000
    challenge = c_string("kMacChallenge")
    sdp = c_string("kMacAnnounceSdp")
    transport = c_string("kMacSetupTransport")
    volume = "volume: -20.000000\r\n"
    requests = [
        "OPTIONS * RTSP/1.0\r\n"
        f"Apple-Challenge: {challenge}\r\nCSeq: 3\r\nDACP-ID: 908989CD41437BB0\r\n"
        "Active-Remote: 3315071233\r\nUser-Agent: AirPlay/1005.13.5\r\n\r\n",
        f"ANNOUNCE rtsp://{host}/1 RTSP/1.0\r\nContent-Length: {len(sdp)}\r\n"
        "Content-Type: application/sdp\r\nCSeq: 4\r\nUser-Agent: AirPlay/1005.13.5\r\n\r\n" + sdp,
    ]
    if session:
        requests += [
            f"SETUP rtsp://{host}/1 RTSP/1.0\r\nTransport: {transport}\r\nCSeq: 5\r\n\r\n",
            f"RECORD rtsp://{host}/1 RTSP/1.0\r\nCSeq: 6\r\nRTP-Info: seq=5518;rtptime=1150881518\r\n\r\n",
        ]
        if with_volume:
            requests.append(
                f"SET_PARAMETER rtsp://{host}/1 RTSP/1.0\r\nContent-Length: {len(volume)}\r\n"
                f"Content-Type: text/parameters\r\nCSeq: 7\r\n\r\n{volume}")
        requests += [
            None,
            f"FLUSH rtsp://{host}/1 RTSP/1.0\r\nRTP-Info: {c_string('kMacFlushRtpInfo')}\r\nCSeq: 8\r\n\r\n",
            f"TEARDOWN rtsp://{host}/1 RTSP/1.0\r\nCSeq: 9\r\n\r\n",
        ]
    with connect(host, port) as sock:
        for request in requests:
            if request is None:
                time.sleep(5)
                continue
            sock.sendall(request.encode("latin-1"))
            print(read_reply(sock), end="")
            print("----")


if __name__ == "__main__":
    main()
