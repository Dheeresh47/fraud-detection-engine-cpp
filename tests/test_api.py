"""API tests: start the real server on a temporary database and call it over HTTP."""
import json
import os
import socket
import subprocess
import time
import urllib.error
import urllib.request
from pathlib import Path

import pytest

ROOT = Path(__file__).resolve().parents[1]
NAME = "fraud_server.exe" if os.name == "nt" else "fraud_server"
BINARY = Path(os.environ.get("FRAUD_SERVER", ROOT / "build" / NAME))


def free_port():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class Server:
    def __init__(self, database):
        self.database = database
        self.start()

    def start(self):
        self.port = free_port()
        self.process = subprocess.Popen(
            [str(BINARY), "--port", str(self.port), "--db", str(self.database)], cwd=ROOT
        )
        for _ in range(100):
            try:
                self.get("/api/health")
                return
            except OSError:
                time.sleep(0.1)
        raise RuntimeError("server did not start")

    def stop(self):
        self.process.terminate()
        self.process.wait(timeout=10)

    def call(self, path, data=None, headers=None):
        url = f"http://127.0.0.1:{self.port}{path}"
        request = urllib.request.Request(url, data=data, headers=headers or {})
        try:
            with urllib.request.urlopen(request, timeout=10) as response:
                return response.status, json.loads(response.read())
        except urllib.error.HTTPError as error:
            body = error.read()
            return error.code, json.loads(body) if body else {}

    def get(self, path):
        return self.call(path)

    def post(self, path, body, content_type="application/json", headers=None):
        raw = body if isinstance(body, bytes) else json.dumps(body).encode()
        return self.call(path, raw, {"Content-Type": content_type, **(headers or {})})


@pytest.fixture
def server(tmp_path):
    s = Server(tmp_path / "test.db")
    yield s
    s.stop()


def payment(user=1, device="phone", ip="1.1.1.1", amount=1000, **extra):
    return {"user_id": user, "device_id": device, "ip": ip, "amount": amount, **extra}


def test_scoring_returns_decision_and_stores_it(server):
    status, body = server.post("/api/transactions", payment())
    assert status == 201
    assert body["decision"] == "ALLOW"
    assert server.get(f"/api/transactions/{body['id']}")[1]["user_id"] == 1
    assert server.get("/api/stats")[1]["total"] == 1


@pytest.mark.parametrize(
    "body",
    [
        payment(amount=0),
        payment(amount=-5),
        payment(amount=10.5),
        payment(amount="100"),
        payment(user=0),
        payment(user=2**40),
        payment(device=""),
        payment(device="x" * 65),
        {"user_id": 1},
        [1, 2],
        b"{not json",
    ],
)
def test_bad_input_is_rejected(server, body):
    status, reply = server.post("/api/transactions", body)
    assert status == 400
    assert reply["error"]
    assert server.get("/api/stats")[1]["total"] == 0


def test_posts_must_be_json_and_local(server):
    assert server.post("/api/reset", b"{}", content_type="text/plain")[0] == 415
    assert server.post("/api/reset", {}, headers={"Host": "evil.example"})[0] == 403


def test_unknown_things_are_404(server):
    assert server.get("/api/transactions/999")[0] == 404
    assert server.post("/api/transactions/999/review", {"verdict": "fraud"})[0] == 404


def test_review_queue_and_append_only_review(server):
    server.post("/api/transactions", payment())
    flagged = server.post("/api/transactions", payment(device="evil", ip="6.6.6.6", amount=200000))[1]
    assert [c["id"] for c in server.get("/api/cases")[1]["items"]] == [flagged["id"]]

    path = f"/api/transactions/{flagged['id']}/review"
    assert server.post(path, {"verdict": "maybe"})[0] == 400
    assert server.post(path, {"verdict": "fraud", "note": "x'); DROP TABLE reviews;--"})[0] == 201
    assert server.post(path, {"verdict": "legit"})[0] == 409
    assert server.get("/api/cases")[1]["items"] == []
    assert "DROP TABLE" in server.get(f"/api/transactions/{flagged['id']}")[1]["review"]["note"]


def test_allowed_payments_cannot_be_reviewed(server):
    body = server.post("/api/transactions", payment())[1]
    assert server.post(f"/api/transactions/{body['id']}/review", {"verdict": "fraud"})[0] == 409


def test_engine_state_survives_a_restart(server):
    server.post("/api/transactions", payment())
    flagged = server.post("/api/transactions", payment(device="new", ip="2.2.2.2", amount=90000))[1]
    server.post(f"/api/transactions/{flagged['id']}/review", {"verdict": "legit"})
    server.stop()
    server.start()
    after = server.post("/api/transactions", payment(device="new", ip="2.2.2.2"))[1]
    assert after["decision"] == "ALLOW"
    assert after["signals"] == []


@pytest.mark.parametrize(
    "scenario,signal",
    [("account_takeover", "NEW_DEVICE"), ("card_testing", "VELOCITY"), ("mule_ring", "SHARED_DEVICE")],
)
def test_attack_simulations_are_caught(server, scenario, signal):
    status, body = server.post("/api/simulate", {"scenario": scenario})
    assert status == 201
    assert any(t["decision"] != "ALLOW" for t in body["items"])
    assert any(s["code"] == signal for t in body["items"] for s in t["signals"])


def test_normal_simulation_raises_nothing(server):
    body = server.post("/api/simulate", {"scenario": "normal"})[1]
    assert {t["decision"] for t in body["items"]} == {"ALLOW"}


def test_unknown_scenario_is_rejected(server):
    assert server.post("/api/simulate", {"scenario": "nope"})[0] == 400


def test_graph_links_accounts_that_share_a_device(server):
    server.post("/api/simulate", {"scenario": "mule_ring"})
    graph = server.get("/api/graph")[1]
    devices = [n for n in graph["nodes"] if n["type"] == "device"]
    assert devices
    assert sum(1 for e in graph["edges"] if e["target"] == devices[0]["id"]) >= 3


def test_rules_model_listing_and_reset(server):
    assert any(r["code"] == "VELOCITY" for r in server.get("/api/rules")[1]["rules"])
    assert "trained" in server.get("/api/model")[1]
    server.post("/api/simulate", {"scenario": "account_takeover"})
    blocked = server.get("/api/transactions?decision=BLOCK&limit=5")[1]["items"]
    assert blocked and all(t["decision"] == "BLOCK" for t in blocked)
    assert server.get("/api/transactions?decision=DROP")[0] == 400
    assert server.get("/api/transactions?limit=abc")[0] == 400
    assert server.post("/api/reset", {})[0] == 200
    assert server.get("/api/stats")[1]["total"] == 0
