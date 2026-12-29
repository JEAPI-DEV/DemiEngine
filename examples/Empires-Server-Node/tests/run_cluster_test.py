#!/usr/bin/env python3
"""Real TLS clients against real standalone and federated Demi server processes."""
import argparse
import contextlib
import json
import os
from pathlib import Path
import secrets
import socket
import ssl
import struct
import subprocess
import time

ROOT = Path(__file__).resolve().parents[3]
PROJECT = ROOT / "examples" / "Empires-Server-Node"


def port():
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        return sock.getsockname()[1]


class Client:
    def __init__(self, number, certificate, name="localhost"):
        context = ssl.create_default_context(cafile=str(certificate))
        self.socket = context.wrap_socket(socket.create_connection(("127.0.0.1", number), timeout=3), server_hostname=name)
        self.socket.settimeout(4)
        self.pending_snapshot = None
        self.expect("hello")

    def close(self):
        self.socket.close()

    def read(self):
        def exact(count):
            value = b""
            while len(value) < count:
                part = self.socket.recv(count - len(value))
                if not part:
                    raise EOFError("TLS server closed the connection")
                value += part
            return value
        while True:
            size = struct.unpack("!I", exact(4))[0]
            assert size <= 60000, "Server exceeded the safe direct/routed frame budget"
            message = json.loads(exact(size))
            if message["type"] != "snapshot_page":
                if message["type"] in ("joined", "left"):
                    self.pending_snapshot = None
                return message
            page = message["payload"]
            assert 1 <= page["part"] <= page["parts"] <= 359
            assert len(page["objects"]) <= 64
            pending = self.pending_snapshot
            if pending is None or pending["tick"] != page["tick"]:
                pending = dict(page, received={})
                self.pending_snapshot = pending
            assert pending["seed"] == page["seed"] and pending["parts"] == page["parts"]
            pending["received"][page["part"]] = page["objects"]
            if len(pending["received"]) == pending["parts"]:
                state = {key: value for key, value in pending.items() if key not in ("part", "parts", "received")}
                state["objects"] = [actor for part in range(1, pending["parts"] + 1) for actor in pending["received"][part]]
                self.pending_snapshot = None
                return {"type": "snapshot", "payload": state}

    def expect(self, kind, predicate=lambda payload: True, timeout=8):
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            message = self.read()
            if message["type"] == kind and predicate(message["payload"]):
                return message["payload"]
        raise AssertionError("Timed out waiting for " + kind)

    def send(self, kind, payload):
        data = json.dumps({"type": kind, "payload": payload}, separators=(",", ":")).encode()
        self.socket.sendall(struct.pack("!I", len(data)) + data)

    def request(self, action, node, **fields):
        self.send("request", dict(action=action, node=node, **fields))

    def directory(self):
        self.send("directory", {})
        return self.expect("directory")["nodes"]


def wait_listen(process, number):
    deadline = time.monotonic() + 15
    while time.monotonic() < deadline:
        assert process.poll() is None, "Server exited before opening TLS listener"
        try:
            with socket.create_connection(("127.0.0.1", number), timeout=0.1):
                return
        except OSError:
            time.sleep(0.05)
    raise AssertionError("TLS server did not start")


def exercise(first_port, second_port, certificate, destination, seed=1001):
    with contextlib.ExitStack() as stack:
        first = Client(first_port, certificate)
        stack.callback(first.close)
        second = Client(second_port, certificate)
        stack.callback(second.close)
        first.request("create", destination, name="Invalid map", player="Azure", map_seed=9999)
        assert "map" in first.expect("error")["message"].lower()
        first.request("create", destination, name="Qualification room", player="Azure", password="local-test-room", map_seed=seed)
        admission = first.expect("joined")
        second.request("join", destination, room=admission["room"], player="Scarlet", password="incorrect")
        assert "password" in second.expect("error")["message"].lower()
        second.request("join", destination, room=admission["room"], player="Scarlet", password="local-test-room")
        assert second.expect("joined")["slot"] == 2
        for seat in range(3, 7):
            guest = Client(second_port, certificate)
            stack.callback(guest.close)
            guest.request("join", destination, room=admission["room"], player="Guest " + str(seat), password="local-test-room")
            assert guest.expect("joined")["slot"] == seat
        extra = Client(second_port, certificate)
        stack.callback(extra.close)
        extra.request("join", destination, room=admission["room"], player="Seventh", password="local-test-room")
        assert "full" in extra.expect("error")["message"].lower()
        second.request("start", destination)
        assert "host" in second.expect("error")["message"].lower()
        first.request("start", destination)
        left = first.expect("snapshot")
        right = second.expect("snapshot")
        assert left["objects"] == right["objects"] and left["seed"] == right["seed"]
        assert left["seed"] == seed
        assert len(left["players"]) == 6 and len(left["objects"]) == 12
        core = next(piece for piece in left["objects"] if piece["kind"] == "core" and piece["owner"] == 1)
        first.request("command", destination, command={"kind": "train", "item": "builder", "id": 1})
        assert first.expect("order")["ok"]
        first.expect("snapshot", lambda state: sum(piece["kind"] == "builder" and piece["owner"] == 1
                     for piece in state["objects"]) == 2, timeout=10)
        first.request("command", destination, command={"kind": "build", "item": "farm", "q": core["q"], "r": core["r"] + 2})
        assert first.expect("order")["ok"]
        second.request("command", destination, command={"kind": "sell", "id": 2})
        assert not second.expect("order")["ok"], "A client sold another player's Builder"

        def working_crew(state):
            site = next((piece for piece in state["objects"] if piece["kind"] == "farm"), None)
            if site is None:
                return []
            return [piece for piece in state["objects"] if piece.get("work_target") == site["id"]
                    and piece.get("working")]

        cooperation = first.expect("snapshot", lambda state: len(working_crew(state)) == 2, timeout=10)
        workers = working_crew(cooperation)
        assert (workers[0]["x"] - workers[1]["x"]) ** 2 + (workers[0]["z"] - workers[1]["z"]) ** 2 > 0.65 ** 2
        second.expect("snapshot", lambda state: len(working_crew(state)) == 2, timeout=10)
        ready = first.expect("snapshot", lambda state: any(piece["kind"] == "farm" and piece["progress"] == 0 for piece in state["objects"]), timeout=15)
        assert ready["tick"] >= 18
        mirrored = second.expect("snapshot", lambda state: state["tick"] >= ready["tick"])
        assert any(piece["kind"] == "farm" for piece in mirrored["objects"])
        first.close()
        # Host departure preserves the surviving human and changes the vacant seat to AI.
        second.expect("snapshot", lambda state: "(AI)" in state["players"][0]["name"])
        second.request("leave", destination)
        second.expect("left")


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--binary", type=Path, default=ROOT / "build/linux-release/demi")
    parser.add_argument("--artifacts", type=Path, default=Path(os.environ.get("XDG_STATE_HOME", str(Path.home() / ".local/state"))) / "demi-engine/benchmarks/empires" / time.strftime("cluster-%Y%m%d-%H%M%S"))
    args = parser.parse_args()
    args.artifacts.mkdir(parents=True, exist_ok=True)
    certificate_dir = args.artifacts / "certs"
    subprocess.run([str(PROJECT / "tests/generate-dev-certs.sh"), str(certificate_dir)], check=True)
    certificate = certificate_dir / "server.crt"
    processes = []
    logs = []
    mesh_token = secrets.token_hex(24)
    numbers = {name: port() for name in ["standalone", "seed", "leaf", "other"]}

    def start(name, parent=None):
        environment = dict(os.environ, DEMI_HEADLESS="1", EMPIRE_NODE_ID=name,
                           EMPIRE_LOBBY_PORT=str(numbers[name]), EMPIRE_CERT=str(certificate),
                           EMPIRE_KEY=str(certificate_dir / "server.key"), EMPIRE_TRUST=str(certificate),
                           EMPIRE_MESH_TOKEN=mesh_token)
        environment.pop("EMPIRE_SEED_HOST", None)
        if parent:
            environment.update(EMPIRE_SEED_HOST="127.0.0.1", EMPIRE_SEED_PORT=str(numbers[parent]))
        log = (args.artifacts / (name + ".log")).open("w")
        logs.append(log)
        process = subprocess.Popen([str(args.binary.resolve()), "serve", "--project", str(PROJECT)],
                                   cwd=ROOT, env=environment, stdout=log, stderr=subprocess.STDOUT)
        processes.append(process)
        wait_listen(process, numbers[name])
        return process

    try:
        start("standalone")
        try:
            Client(numbers["standalone"], certificate, "wrong.example")
            raise AssertionError("Certificate name mismatch was accepted")
        except ssl.SSLCertVerificationError:
            pass
        for seed in (1001, 1003, 1004, 1005):
            exercise(numbers["standalone"], numbers["standalone"], certificate, "standalone", seed=seed)
        print("EMPIRES_STANDALONE_OK", flush=True)
        native_environment = dict(os.environ, DEMI_HEADLESS="1", EMPIRE_TRUST=str(certificate),
                                  EMPIRE_E2E_PORT=str(numbers["standalone"]))
        with (args.artifacts / "native-lobby-e2e.log").open("w") as native_log:
            subprocess.run([str(args.binary.resolve()), "test", "linux", "--project", str(ROOT / "examples/Empires"),
                            "--timeout", "60", "--max-frames", "18000"], cwd=ROOT, env=native_environment,
                           stdout=native_log, stderr=subprocess.STDOUT, check=True, timeout=70)
        print("EMPIRES_NATIVE_LOBBY_OK", flush=True)
        start("seed")
        leaf = start("leaf", "seed")
        start("other", "seed")
        directory_client = Client(numbers["seed"], certificate)
        try:
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                if {node["id"] for node in directory_client.directory()} == {"seed", "leaf", "other"}:
                    break
                time.sleep(0.2)
            else:
                raise AssertionError("Leaves failed to register with seed")
            exercise(numbers["seed"], numbers["other"], certificate, "leaf", seed=1002)
            print("EMPIRES_FEDERATED_OK", flush=True)
            leaf.terminate()
            leaf.wait(timeout=5)
            deadline = time.monotonic() + 8
            while time.monotonic() < deadline:
                if "leaf" not in {node["id"] for node in directory_client.directory()}:
                    break
                time.sleep(0.2)
            else:
                raise AssertionError("Offline node remained in directory")
            print("EMPIRES_NODE_FAILURE_OK", flush=True)
        finally:
            directory_client.close()
        print("EMPIRES_CLUSTER_OK artifacts=" + str(args.artifacts), flush=True)
    finally:
        for process in processes:
            if process.poll() is None:
                process.terminate()
        for process in processes:
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
        for log in logs:
            log.close()


if __name__ == "__main__":
    main()
