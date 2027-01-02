#!/usr/bin/env python3
"""Exercise same-second updates and delayed replay with two isolated Kamailio nodes and db_text."""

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
        else (f'modparam("dmq_usrloc", "order_ruid", {int(args.mode == "on")})')
    )
    cfg = tmp / f"{n}.cfg"
    cfg.write_text(f"""#!KAMAILIO
server_id={n}
listen=udp:{ip}:8090
listen=tcp:{ip}:5070
children=4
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
    if (method=="KDMQ") {{ dmq_handle_message(); exit; }}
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
            rows.append((fields["Ruid"], fields["Call-ID"]))
    return rows


def connect():
    return socket.create_connection(("127.0.0.1", 5070), 3)


def deliver(ruid, action, revision, callid, timestamp, contact_port=5090):
    payload = json.dumps(
        dict(
            action=action,
            aor="demo",
            ruid=ruid,
            c=f"sip:demo@127.0.0.1:{contact_port};transport=tcp",
            callid=callid,
            cseq=1,
            expires=timestamp + 600,
            last_modified=timestamp,
            server_id=1,
            user_agent="fixture",
            **({"mt_rev": str(revision)} if args.mode == "on" else {}),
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
    # Keep a sibling valid so ul.lookup still works after removal.
    with connect() as sibling:
        register(sibling, 5091, 1)
        wait(lambda: len(bindings(2, 5091)) == 1)
        other = bindings(1, 5091)
        now = int(time.time())
        if args.mode == "on":
            # A real DMQ sender must also version its own registrations.
            deliver(other[0][0], 1, 1, "obsolete", now + 1, 5091)
            assert bindings(2, 5091) == other
        key = "fixture-1"
        expected = [(key, "new")]
        deliver(key, 1, 12, "new", now)
        assert bindings(2, 5090) == expected
        deliver(key, 1, 11, "old", now)
        stale = bindings(2, 5090)
        print("after reordered update", stale)
        assert stale == (expected if args.mode == "on" else [(key, "old")])
        deliver(key, 1, 13, "new", now)
        deliver(key, 2, 10, "old", now)
        print("after delayed delete", bindings(2, 5090))
        if args.mode == "on":
            assert bindings(2, 5090) == expected
            deliver(key, 2, 14, "new", now)
            assert not bindings(2, 5090)
            deliver(key, 1, 13, "new", now)
            assert not bindings(2, 5090)
            deliver(key, 1, 15, "fresh", now)
            assert bindings(2, 5090) == [(key, "fresh")]
        else:
            assert not bindings(2, 5090)
        assert bindings(1, 5091) == bindings(2, 5091) == other
        print("ordering", args.mode, "PASS")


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
