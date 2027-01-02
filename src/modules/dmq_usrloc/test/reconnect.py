#!/usr/bin/env python3
"""Exercise a missed TCP expiry with two isolated Kamailio nodes and db_text."""

import argparse
import json
from pathlib import Path
import re
import shutil
import socket
import subprocess as sp
import tempfile
import time

parser = argparse.ArgumentParser()
parser.add_argument("--scenario", choices=["changed", "same"], default="same")
parser.add_argument("tree", type=Path, help="CMake build directory")
parser.add_argument("--mode", choices=["stock", "off", "on"], required=True)
args = parser.parse_args()
tree = args.tree.resolve()
if [i[1] for i in socket.if_nameindex()] != ["lo"] or not __debug__:
    raise RuntimeError("run in an isolated loopback namespace without python -O")


def rpc(n, *args):
    return sp.check_output(
        [tree / "utils/kamcmd/kamcmd", "-s", f"unix:{tmp}/ctl{n}", *args],
        text=True,
        stderr=sp.DEVNULL,
        timeout=3,
    )


def wait(check):
    for _ in range(100):
        try:
            if check():
                return
        except sp.CalledProcessError:
            pass
        time.sleep(0.1)
    raise AssertionError(f"timeout at test line {check.__code__.co_firstlineno}")


def start(n):
    db = tmp / str(n)
    db.mkdir()
    for name in ("location", "location_attrs", "version"):
        shutil.copy(
            Path(__file__).resolve().parents[4] / "utils/kamctl/dbtext/kamailio" / name,
            db,
        )
    ip = f"127.0.0.{n}"
    opt = (
        ""
        if args.mode == "stock"
        else (f'modparam("dmq_usrloc", "replace_peer_ruid", {int(args.mode == "on")})')
    )
    cfg = tmp / f"{n}.cfg"
    cfg.write_text(f"""#!KAMAILIO
server_id={n}
listen=udp:{ip}:8090
listen=tcp:{ip}:5070
children=1
tcp_children=1
mpath="{tree}/src/modules/"
loadmodule "pv.so"
loadmodule "tm.so"
loadmodule "sl.so"
loadmodule "ctl.so"
loadmodule "db_text.so"
loadmodule "usrloc.so"
loadmodule "registrar.so"
loadmodule "dmq.so"
loadmodule "dmq_usrloc.so"
loadmodule "xlog.so"

modparam("ctl","binrpc","unix:{tmp}/ctl{n}")
modparam("usrloc","db_url","text://{db}")
modparam("usrloc","db_mode",2)
modparam("usrloc","handle_lost_tcp",1)
modparam("usrloc","timer_interval",{2 if n == 1 else 6})
modparam("dmq","server_address","sip:{ip}:8090")
modparam("dmq","notification_address","sip:127.0.0.{3-n}:8090")
modparam("dmq_usrloc","enable",1)
{opt}
request_route {{
    if (method=="KDMQ") {{ if (!($ci =~ "^late-") && $rb =~ "action[^0-9]+2" && $rb =~ "test-5090" && $rb =~ "cseq[^0-9]+10") {{ sl_send_reply("200","OK"); exit; }}
        dmq_handle_message(); exit; }}
    if (method=="REGISTER") {{ save("location"); exit; }}
}}
""")
    procs.append(
        sp.Popen(
            [
                tree / "src/kamailio",
                "-Y",
                str(tmp),
                "-DD",
                "-E",
                "-m",
                "32",
                "-M",
                "8",
                "-f",
                cfg,
            ],
            cwd=tmp,
        )
    )
    wait(lambda: rpc(n, "dmq.list_nodes"))


def register(sock, port, seq, expires=600, epoch="test"):
    msg = f"""REGISTER sip:lab.invalid SIP/2.0
Via: SIP/2.0/TCP 127.0.0.1:{sock.getsockname()[1]};branch=z9hG4bK-{port}-{seq};rport
From: <sip:demo@lab.invalid>;tag=reg{port}
To: <sip:demo@lab.invalid>
Call-ID: {epoch}-{port}@lab.invalid
CSeq: {seq} REGISTER
Contact: <sip:demo@127.0.0.1:{port};transport=tcp>;expires={expires}
Max-Forwards: 8
Content-Length: 0

"""
    sock.sendall(msg.replace("\n", "\r\n").encode())
    reply = b""
    while b"\r\n\r\n" not in reply:
        data = sock.recv(4096)
        assert data
        reply += data
    assert reply.startswith(b"SIP/2.0 200"), reply


def bindings(n, port):
    report = rpc(n, "ul.lookup", "location", "s:demo")
    rows = []
    for block in report.split("Contact: {")[1:]:
        fields = dict(re.findall(r"^\s*([\w-]+): (.*)$", block, re.M))
        if fields["Address"] == f"sip:demo@127.0.0.1:{port};transport=tcp":
            rows.append((fields["Ruid"], int(fields["CSeq"])))
    return rows


def connect():
    return socket.create_connection(("127.0.0.1", 5070), 3)


def delayed(ruid, action):
    """Replay a prior update or removal on the isolated peer channel."""
    now = int(time.time())
    payload = json.dumps(
        dict(
            action=action,
            aor="demo",
            ruid=ruid,
            c="sip:demo@127.0.0.1:5090;transport=tcp",
            callid="test-5090@lab.invalid",
            cseq=10,
            expires=now + 300,
            last_modified=now - 10,
            server_id=1,
            user_agent="fixture",
        )
    )
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as udp:
        udp.bind(("127.0.0.1", 0))
        udp.settimeout(3)
        port = udp.getsockname()[1]
        msg = f"""KDMQ sip:usrloc@127.0.0.2:8090 SIP/2.0
Via: SIP/2.0/UDP 127.0.0.1:{port};branch=z9hG4bK-late-{port};rport
From: <sip:usrloc@127.0.0.1:8090>;tag=prior
To: <sip:usrloc@127.0.0.2:8090>
Call-ID: late-{port}@lab.invalid
CSeq: {action} KDMQ
Max-Forwards: 8
Content-Type: application/json
Content-Length: {len(payload)}

{payload}"""
        udp.sendto(msg.replace("\n", "\r\n").encode(), ("127.0.0.2", 8090))
        assert udp.recv(4096).startswith(b"SIP/2.0 200")


def exercise():
    for n in (1, 2):
        start(n)
    wait(
        lambda: all(
            rpc(n, "dmq.list_nodes").count("status: active") == 2 for n in (1, 2)
        )
    )
    with connect() as sibling, connect() as second:
        register(sibling, 5091, 1)
        wait(lambda: len(bindings(2, 5091)) == 1)
        other = bindings(1, 5091)
        with connect() as first:
            register(first, 5090, 10)
            wait(lambda: len(bindings(2, 5090)) == 1)
            old = bindings(1, 5090)
            assert old == bindings(2, 5090)
            time.sleep(6.4)  # allow both usrloc timers to persist the replica
        wait(lambda: not bindings(1, 5090))
        wait(lambda: old[0][0] not in rpc(1, "ul.dump"))
        # Without the expiry hook, model a missed removal on the replica.
        print("old", old, "retained", bindings(2, 5090))
        assert bindings(2, 5090) == old
        epoch, seq = ("fresh", 2) if args.scenario == "changed" else ("test", 11)
        register(second, 5090, seq, epoch=epoch)
        wait(lambda: [s for _, s in bindings(2, 5090)] == [seq])
        new = bindings(1, 5090)
        assert len(new) == 1 and new[0][0] != old[0][0]
        fixed = args.mode == "on"
        print("origin", new, "replica", bindings(2, 5090))
        assert bindings(2, 5090) == (new if fixed else [(old[0][0], seq)])
        if fixed:
            assert old[0][0] in rpc(2, "ul.dump")  # still awaiting write-back
            for pending in (True, False):
                if not pending:
                    wait(lambda: old[0][0] not in rpc(2, "ul.dump"))
                for action in (1, 2):
                    delayed(old[0][0], action)
                    assert bindings(2, 5090) == new

        if args.scenario == "changed":
            epoch = "again"
        register(second, 5090, seq + 1, epoch=epoch)
        wait(lambda: [s for _, s in bindings(2, 5090)] == [seq + 1])
        assert (bindings(1, 5090) == bindings(2, 5090)) == fixed
        register(second, 5090, seq + 2, 0, epoch=epoch)
        wait(lambda: not bindings(1, 5090))
        if fixed:
            wait(lambda: not bindings(2, 5090))
        time.sleep(6.4)
        assert bool(bindings(2, 5090)) != fixed
        assert bindings(1, 5091) == bindings(2, 5091) == other
        print(
            args.scenario,
            "PASS",
            (
                "IDs aligned and unregister propagated"
                if fixed
                else "stale registration reproduced"
            ),
        )


with tempfile.TemporaryDirectory() as name:
    tmp = Path(name)
    procs = []
    try:
        exercise()
    finally:
        for proc in reversed(procs):
            if proc.poll() is None:
                proc.terminate()
                proc.wait(8)
