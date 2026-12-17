#!/usr/bin/env python3
"""Isolated native-engine IPC test; never requests capture/output or changes login items.
Usage: python3 tools/tests/engine_ipc_test.py /path/to/AC3DTSBridgeEngine
"""
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import time

engine = Path(sys.argv[1]).resolve()
name = f"AC3DTSBridge.ipc-test.{os.getpid()}"
# QLocalSocket's relative Unix name resolves in QDir::tempPath().
address = str(Path(tempfile.gettempdir()) / name)
with tempfile.TemporaryDirectory(prefix="bridge-engine-ipc-") as root:
    process = subprocess.Popen([str(engine), "--ipc-name", name, "--data-dir", root], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    peer = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    peer.settimeout(3)
    try:
        deadline = time.monotonic() + 5
        while True:
            if process.poll() is not None:
                raise RuntimeError(f"engine exited early: {process.communicate()}")
            try:
                peer.connect(address)
                break
            except (FileNotFoundError, ConnectionRefusedError):
                if time.monotonic() > deadline:
                    raise
                time.sleep(.05)
        reader = peer.makefile("rb")
        def receive(predicate=lambda item: True):
            deadline = time.monotonic() + 4
            while time.monotonic() < deadline:
                value = json.loads(reader.readline())
                if predicate(value):
                    return value
            raise AssertionError("expected response not received")
        def send(value):
            peer.sendall(json.dumps(value).encode() + b"\n")
        state = receive(lambda x: "state" in x)
        assert state["version"] == 2 and state["state"] == 0 and state["active"] is False
        assert len(state["peaks"]) == 6 and all(value == -60 for value in state["peaks"])
        assert state["packets"] == 0
        send({"version": 999, "command": "status"})
        assert "protocol" in receive(lambda x: "state" not in x)["error"].lower()
        peer.sendall(b"not-json\n")
        assert "malformed" in receive(lambda x: "state" not in x)["error"].lower()
        send({"version": 2, "command": "unknown-test-command"})
        assert "Unknown command" in receive(lambda x: "state" not in x)["error"]
        # Validation must reject before creating a capture worker.
        send({"version": 2, "command": "start", "inputUid": "", "outputUid": "", "codec": "ac3", "mapping": [0,1,2,3,4,5]})
        rejected = receive(lambda x: x.get("state") == 4)
        assert rejected["active"] is False and rejected["packets"] == 0
        assert "Select input" in rejected["error"]
        # An oversized second client is disconnected without affecting the main client.
        other = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        other.connect(address)
        other.sendall(b"x" * 65537)
        other.close()
        send({"version": 2, "command": "status"})
        assert receive(lambda x: "state" in x)["version"] == 2
        send({"version": 2, "command": "shutdown"})
        assert process.wait(timeout=5) == 0
        signal_name = name + ".sig"
        signal_peer = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        signaled = subprocess.Popen([str(engine), "--ipc-name", signal_name, "--data-dir", root], stdout=subprocess.PIPE, stderr=subprocess.PIPE)
        try:
            deadline = time.monotonic() + 5
            while True:
                try:
                    signal_peer.connect(str(Path(tempfile.gettempdir()) / signal_name))
                    break
                except (FileNotFoundError, ConnectionRefusedError):
                    if time.monotonic() > deadline:
                        raise
                    time.sleep(.05)
            signaled.terminate()
            assert signaled.wait(timeout=5) == 0
        finally:
            signal_peer.close()
            if signaled.poll() is None:
                signaled.kill()
                signaled.wait()
        print("PASS: isolated engine status, real silent meters, protocol/JSON/command validation, no-device rejection, IPC shutdown and SIGTERM cleanup")
    finally:
        peer.close()
        if process.poll() is None:
            process.terminate()
            try:
                process.wait(timeout=3)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
