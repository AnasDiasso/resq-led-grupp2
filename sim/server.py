#!/usr/bin/env python3
"""
resQ-simulator: en karta i webbläsaren som visar vad som händer mellan noderna.

  python3 sim/server.py                          bara simulering (alla noder virtuella)
  python3 sim/server.py --port COM3              koppla ett riktigt kort (USB) till kartan
  python3 sim/server.py --port COM3 --port COM5  flera kort
  python3 sim/server.py --exec "host_test/node_host 3"   nod som datorprogram (test utan kort)
  python3 sim/server.py --port auto --echo       visa kortets Serial-text i terminalen (som Serial Monitor)
  python3 sim/server.py --bridge COM7            bryggnod (K-ID 32): virtuella noder larmar riktiga kort över radio
  python3 sim/server.py --bridge COM7 --echo     ... och visa bryggans rader (HELLO och oförändrad STATUS döljs)
  python3 sim/server.py --bridge COM7 --echo-all ... och visa varje rad från bryggan

Öppna sedan http://127.0.0.1:8000. Klicka på en nod för att larma/stänga av den.
Riktiga kort kopplas via USB (Serial 115200) och ska heta olika NODE_ID. Stäng PlatformIOs Serial Monitor
först, eftersom bara ett program kan använda porten. Med --echo blir terminalen en Serial Monitor i stället:
kortets rader skrivs ut, och det du skriver (t.ex. s, a9, b) skickas till korten. "8:b" skickar bara till nod 8.
Kräver bara Python 3.9+. Seriekopplingen kräver också:  pip install pyserial
"""

import argparse
import json
import os
import shlex
import subprocess
import sys
import threading
import time
from collections import deque
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import routing  # noqa: E402
import lampview  # noqa: E402
import alarmcodec  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
ALARM_S = 300  # larm gäller 5 minuter, som i noden
MATCH_GRACE_S = (
    1.5  # så länge väntar vi innan vi jämför kortets lampor med simuleringen
)
BAUD = 115200


# ---------------------------------------------------------------------------
# Kort (riktigt via USB, eller datorprogram för test)
# ---------------------------------------------------------------------------
class Board(threading.Thread):
    def __init__(self, hub, label):
        super().__init__(daemon=True)
        self.hub = hub
        self.label = label
        self.node_id = None
        self.connected = False
        self.signal = None
        self.signal_since = 0.0
        self.wlock = threading.Lock()

    def write(self, text):
        raise NotImplementedError


class SerialBoard(Board):
    def __init__(self, hub, port):
        super().__init__(hub, port)
        self.port = port
        self.ser = None

    def write(self, text):
        with self.wlock:
            if self.ser is not None:
                try:
                    self.ser.write(text.encode())
                except Exception:
                    pass

    def run(self):
        try:
            import serial
        except ImportError:
            self.hub.log("pyserial saknas. Installera med: pip install pyserial", "fel")
            return
        while True:
            try:
                self.ser = serial.Serial(self.port, BAUD, timeout=0.3)
                self.connected = True
                self.hub.log(f"Ansluten till {self.port}", "info")
                self.hub.changed()
                time.sleep(2.0)  # kortet startar om när porten öppnas
                self.write("h\n")  # be kortet presentera sig
                buf = b""
                while True:
                    chunk = self.ser.read(256)
                    if chunk:
                        buf += chunk
                        while b"\n" in buf:
                            line, buf = buf.split(b"\n", 1)
                            self.hub.on_line(
                                self, line.decode(errors="replace").strip()
                            )
            except Exception as e:
                if self.connected:
                    self.hub.log(f"Tappade kontakten med {self.port}: {e}", "fel")
                self.connected = False
                self.ser = None
                self.hub.changed()
                time.sleep(3.0)


class ProcBoard(Board):
    def __init__(self, hub, cmd):
        super().__init__(hub, cmd)
        self.cmd = cmd
        self.proc = None

    def write(self, text):
        with self.wlock:
            if self.proc and self.proc.stdin:
                try:
                    self.proc.stdin.write(text)
                    self.proc.stdin.flush()
                except Exception:
                    pass

    def run(self):
        self.proc = subprocess.Popen(
            shlex.split(self.cmd),
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            text=True,
            bufsize=1,
        )
        self.connected = True
        self.hub.log(f"Startade {self.cmd}", "info")
        self.hub.changed()
        for line in self.proc.stdout:
            self.hub.on_line(self, line.strip())
        self.connected = False
        self.hub.log(f"{self.cmd} avslutades", "fel")
        self.hub.changed()


class BridgeBoard(Board):
    """Bryggnoden (K-ID 32, src/bridge/) på USB: kopplar simulatorns virtuella noder till riktiga kort över
    Grupp K:s radionät. Protokollet (en rad per meddelande) beskrivs i src/bridge/bridge_proto.h:

      till bryggan    TX <28 hex>           larmpaket som simulatorn har signerat för en virtuell nod
      från bryggan    RX <K-ID> <28 hex>    larmpaket från radionätet (bryggan kontrollerar inte HMAC)
                      LINK <K-ID> up|down, HELLO <K-ID>, TXOK, ERR <orsak>, BRIDGE READY <K-ID>

    HELLO kommer från varje nod varannan sekund (RESQ_MSG_HELLO). En nod som hörts de senaste HELLO_TIMEOUT_S
    sekunderna visas som uppkopplad (grön ring), annars som tappad (grå ring). K:s LINK räcker inte, eftersom
    K:s statuscallback inte säger till när en nod hörs första gången.

    Hubben skickar samma textkommandon som till sladdkopplade kort (a<nod>, d<nod>, c). Bryggan gör om dem
    till signerade paket. Bara larm som simulatorn själv har startat skickas ut, så ett larm som kom från
    radion skickas aldrig tillbaka. Ett paket som simulatorn själv har skickat och som kommer tillbaka
    (eko) tillämpas inte igen."""

    REANNOUNCE_S = 10.0  # som REANNOUNCE_MS i noden: broadcast har ingen ACK
    CANCEL_RESEND_S = 2.0  # som CANCEL_RESEND_MS i noden
    BRIDGE_ID = 32
    COMM_ID_OFFSET = 4  # K-ID = nod + 4 (src/comm_ids.h)
    HELLO_TIMEOUT_S = 7.0  # tre missade HELLO (varannan sekund) = tappad, som K:s keep-alive

    def __init__(self, hub, port, key, opener=None):
        super().__init__(hub, f"brygga {port}")
        self.port = port
        self.is_bridge = True
        self.codec = alarmcodec.AlarmCodec(key)
        self.opener = opener
        self.ser = None
        self.own = deque(maxlen=1024)  # (nod, nonce) som simulatorn själv har skickat
        self.own_set = set()
        self.announced = {}  # nod -> senaste ALERT (bara larm som simulatorn startat)
        self.cancel_again = {}  # nod -> när avstängningen skickas en gång till
        self.radio_nodes = set()  # riktiga kort som har hörts på radion (nod = K-ID - 4)
        self.seen = {}  # nod -> time.monotonic() för senaste HELLO (eller LINK up)
        self.lost = set()  # noder som har hörts men inte längre hörs
        self.up_before = frozenset()  # uppkopplade vid förra tick(), för att märka ändringar
        self.status = {}  # nod -> {"node": "aktiv"/"fel", "empty": "okänt"/"tomt"/"upptaget", "passage": antal}
        self.stats = {"tx": 0, "rx": 0, "bad": 0, "dup": 0, "echo": 0, "err": 0}

    # --- till bryggan ---
    def _send_line(self, text):
        with self.wlock:
            if self.ser is not None:
                try:
                    self.ser.write(text.encode())
                except Exception:
                    pass

    def _remember_own(self, sender, nonce):
        if len(self.own) == self.own.maxlen:
            self.own_set.discard(self.own[0])
        self.own.append((sender, nonce))
        self.own_set.add((sender, nonce))

    def send(self, command, sender):
        pkt, nonce = self.codec.encode(command, sender)
        self._remember_own(sender, nonce)
        self.stats["tx"] += 1
        self._send_line(f"TX {pkt.hex().upper()}\n")

    def write(self, text):
        """Kommandon från hubben (samma som till sladdkopplade kort)."""
        now = time.monotonic()
        for cmd in text.split("\n"):
            cmd = cmd.strip()
            if len(cmd) > 1 and cmd[0] == "a" and cmd[1:].isdigit():
                nid = int(cmd[1:])
                if nid in self.hub.topo.nodes:
                    self.cancel_again.pop(nid, None)
                    self.announced[nid] = now
                    self.send(alarmcodec.CMD_ALERT, nid)
            elif len(cmd) > 1 and cmd[0] == "d" and cmd[1:].isdigit():
                self._cancel(int(cmd[1:]), now)
            elif cmd == "c":
                for nid in list(self.announced):
                    self._cancel(nid, now)

    def _cancel(self, nid, now):
        if nid in self.announced:  # bara larm som simulatorn själv har startat
            del self.announced[nid]
            self.cancel_again[nid] = now + self.CANCEL_RESEND_S
            self.send(alarmcodec.CMD_CANCEL, nid)

    def tick(self, now=None):
        """Upprepar aktiva virtuella larm var 10:e sekund och avstängningen en gång efter 2 s."""
        now = time.monotonic() if now is None else now
        with self.hub.cond:
            for nid, last in list(self.announced.items()):
                a = self.hub.alarms.get(nid)
                if a is None or a.get("origin") != "simulerad":
                    del self.announced[nid]  # larmet gick ut eller togs över
                elif now - last >= self.REANNOUNCE_S:
                    self.announced[nid] = now
                    self.send(alarmcodec.CMD_ALERT, nid)
            for nid, due in list(self.cancel_again.items()):
                if now >= due:
                    del self.cancel_again[nid]
                    if nid not in self.announced:
                        self.send(alarmcodec.CMD_CANCEL, nid)
        self._check_links(now)

    def announce_all(self):
        """Efter (om)start av bryggan: skicka alla virtuella larm som pågår."""
        with self.hub.cond:
            for nid, a in self.hub.alarms.items():
                if a.get("origin") == "simulerad":
                    self.write(f"a{nid}\n")

    # --- från bryggan ---
    def handle_line(self, line):
        line = line.strip()
        if not line:
            return
        parts = line.split()
        # --echo visar bara ändringar: "jag lever" (varannan sekund) och STATUS (var 30:e sekund) skrivs ut av
        # _check_links och _on_status när något ändras. --echo-all visar varje rad.
        if self.hub.echo and (self.hub.echo_all or parts[0] not in ("HELLO", "STATUS")):
            self._echo(line)
        if parts[0] == "RX" and len(parts) == 3:
            self._on_rx(parts[1], parts[2])
        elif parts[0] == "LINK" and len(parts) == 3:
            kid = parts[1]
            who = f"K-ID {kid}"
            if kid.isdigit() and self.COMM_ID_OFFSET < int(kid) < self.BRIDGE_ID:
                nid = int(kid) - self.COMM_ID_OFFSET
                who += f" (nod {nid})"
                if nid in self.hub.topo.nodes:
                    with self.hub.cond:
                        if parts[2] == "up":
                            self.seen[nid] = time.monotonic()
                        else:
                            self.seen.pop(nid, None)
                            self.lost.add(nid)
                            self.up_before = self.up_before - {nid}  # nästa HELLO ger grönt igen
                    self.hub.changed()
            self.hub.log(f"Radio: {who} {'hörs' if parts[2] == 'up' else 'tappad'}", "info" if parts[2] == "up" else "varning")
        elif parts[0] == "HELLO" and len(parts) == 2 and parts[1].isdigit():
            self._on_hello(int(parts[1]))
        elif parts[0] == "STATUS" and len(parts) == 4:
            self._on_status(parts[1], parts[2], parts[3])
        elif parts[0] == "BRIDGE" and len(parts) >= 2 and parts[1] == "READY":
            self.connected = True
            self.hub.log(f"Bryggnoden på {self.port} är redo ({line})", "info")
            self.announce_all()
            self.hub.changed()
        elif parts[0] == "ERR":
            self.stats["err"] += 1
            self.hub.log(f"Bryggan: {line}", "fel")
        elif parts[0].startswith("VARNING"):
            self.hub.log(f"Bryggan: {line}", "varning")

    def _on_hello(self, kid, now=None):
        nid = kid - self.COMM_ID_OFFSET
        if nid not in self.hub.topo.nodes:
            return
        now = time.monotonic() if now is None else now
        with self.hub.cond:
            self.seen[nid] = now
        self._check_links(now)

    # Statusmeddelanden från noderna (node_messaging.cpp): typ 2 = tomt/upptaget, 3 = aktiv/fel, 4 = personantal
    STATUS_EMPTY, STATUS_NODE, STATUS_PASSAGE = 2, 3, 4
    EMPTY_TEXT = {0: "okänt", 1: "tomt", 2: "upptaget"}
    NODE_TEXT = {0: "fel", 1: "aktiv"}

    def _echo(self, line):
        text = self.describe(line)
        print(f"[brygga] {line}" + (f"   ({text})" if text else ""), flush=True)

    def _who(self, kid):
        if self.COMM_ID_OFFSET < kid < self.BRIDGE_ID:
            return f"nod {kid - self.COMM_ID_OFFSET}"
        return "bryggan" if kid == self.BRIDGE_ID else f"K:s kort {kid}"

    def describe(self, line):
        """Läsbar förklaring av en rad från bryggan, för --echo. "" om det inte finns något att förklara."""
        p = line.split()
        try:
            if p[0] == "STATUS" and len(p) == 4:
                kid, typ, data = int(p[1]), int(p[2]), bytes.fromhex(p[3])
                if typ == self.STATUS_NODE and len(data) == 1:
                    return f"{self._who(kid)}: {self.NODE_TEXT.get(data[0], '?')}"
                if typ == self.STATUS_EMPTY and len(data) == 1:
                    return f"{self._who(kid)}: närvaro {self.EMPTY_TEXT.get(data[0], '?')}"
                if typ == self.STATUS_PASSAGE and len(data) == 2:
                    return f"{self._who(kid)}: {data[0] | (data[1] << 8)} personer"
            elif p[0] == "RX" and len(p) == 3:
                data = bytes.fromhex(p[2])
                what = {alarmcodec.CMD_ALERT: "larm", alarmcodec.CMD_CANCEL: "avstängning"}.get(data[0], "okänt kommando")
                return f"{what} från nod {data[1]} (via {self._who(int(p[1]))})"
            elif p[0] == "HELLO" and len(p) == 2:
                return f"{self._who(int(p[1]))} hörs"
            elif p[0] == "LINK" and len(p) == 3:
                return f"{self._who(int(p[1]))} {'hörs' if p[2] == 'up' else 'tappad'}"
        except (ValueError, IndexError):
            return "ogiltig rad"
        return ""

    def _on_status(self, kid_s, typ_s, hexdata):
        try:
            kid, typ, data = int(kid_s), int(typ_s), bytes.fromhex(hexdata)
        except ValueError:
            self.stats["bad"] += 1
            return
        nid = kid - self.COMM_ID_OFFSET
        if nid not in self.hub.topo.nodes:
            return
        if typ == self.STATUS_NODE and len(data) == 1 and data[0] in self.NODE_TEXT:
            key, value = "node", self.NODE_TEXT[data[0]]
        elif typ == self.STATUS_EMPTY and len(data) == 1 and data[0] in self.EMPTY_TEXT:
            key, value = "empty", self.EMPTY_TEXT[data[0]]
        elif typ == self.STATUS_PASSAGE and len(data) == 2:
            key, value = "passage", data[0] | (data[1] << 8)
        else:
            self.stats["bad"] += 1
            return
        with self.hub.cond:
            st = self.status.setdefault(nid, {})
            if st.get(key) == value:
                return  # samma som förut (upprepas var 30:e sekund): inget att rita om
            st[key] = value
        if self.hub.echo and not self.hub.echo_all:
            self._echo(f"STATUS {kid_s} {typ_s} {hexdata}")
        label = {"node": "nodstatus", "empty": "närvaro", "passage": "personer"}[key]
        self.hub.log(f"Status: {self.hub.node_name(nid)}: {label} {value}", "varning" if value == "fel" else "info")
        self.hub.changed()

    def radio_status(self, now=None):
        """nod -> True (uppkopplad) / False (har hörts men tappats). Noder som aldrig hörts finns inte med."""
        now = time.monotonic() if now is None else now
        st = {nid: False for nid in self.lost}
        for nid, t in self.seen.items():
            st[nid] = now - t < self.HELLO_TIMEOUT_S
        return st

    def _check_links(self, now):
        """Loggar och ritar om när en nod blir uppkopplad eller tappas."""
        with self.hub.cond:
            st = self.radio_status(now)
            up = frozenset(n for n, ok in st.items() if ok)
            if up == self.up_before:
                return
            for nid in sorted(up - self.up_before):
                self.lost.discard(nid)
                self.hub.log(f"Radio: {self.hub.node_name(nid)} är uppkopplad (K-ID {nid + self.COMM_ID_OFFSET})", "info")
                if self.hub.echo:
                    print(f"[brygga] nod {nid} är uppkopplad (K-ID {nid + self.COMM_ID_OFFSET})", flush=True)
            for nid in sorted(self.up_before - up):
                self.lost.add(nid)
                self.seen.pop(nid, None)
                self.hub.log(f"Radio: {self.hub.node_name(nid)} hörs inte längre (K-ID {nid + self.COMM_ID_OFFSET})", "varning")
                if self.hub.echo:
                    print(f"[brygga] nod {nid} hörs inte längre (K-ID {nid + self.COMM_ID_OFFSET})", flush=True)
            self.up_before = up
        self.hub.changed()

    def _on_rx(self, src, hexdata):
        try:
            kid = int(src)
            data = bytes.fromhex(hexdata)
        except ValueError:
            self.stats["bad"] += 1
            return
        r = self.codec.check(data)
        if r is None:  # fel längd, okänt kommando eller fel HMAC (fel nyckel / ändrat paket)
            self.stats["bad"] += 1
            self.hub.log(f"Radio: paket från K-ID {kid} avvisat (signaturen stämmer inte)", "varning")
            return
        command, sender, nonce = r
        if (sender, nonce) in self.own_set:  # vårt eget paket som kommit tillbaka
            self.stats["echo"] += 1
            return
        if not self.codec.remember(sender, nonce):  # samma paket en gång till (kopia eller uppspelning)
            self.stats["dup"] += 1
            return
        self.stats["rx"] += 1
        if kid == sender + self.COMM_ID_OFFSET:
            self.radio_nodes.add(sender)  # kortet skickade sitt eget larm: det är ett riktigt kort
        self.hub.on_radio(self, command, sender, kid)

    def run(self):
        while True:
            try:
                if self.opener is not None:
                    self.ser = self.opener()
                else:
                    import serial

                    self.ser = serial.Serial(self.port, BAUD, timeout=0.3)
                with self.hub.cond:  # kortet startar om när porten öppnas: börja om från början
                    self.seen.clear()
                    self.lost.clear()
                    self.up_before = frozenset()
                self.hub.log(f"Ansluten till bryggnoden på {self.port}", "info")
                self.hub.changed()
                if self.opener is None:
                    time.sleep(2.0)  # kortet startar om när porten öppnas
                self._send_line("h\n")  # bryggan svarar BRIDGE READY
                buf = b""
                while True:
                    chunk = self.ser.read(256)
                    if chunk:
                        buf += chunk
                        while b"\n" in buf:
                            line, buf = buf.split(b"\n", 1)
                            self.handle_line(line.decode(errors="replace"))
                    self.tick()
            except ImportError:
                self.hub.log("pyserial saknas. Installera med: pip install pyserial", "fel")
                return
            except Exception as e:
                if self.connected:
                    self.hub.log(f"Tappade kontakten med bryggnoden på {self.port}: {e}", "fel")
                self.connected = False
                self.ser = None
                with self.hub.cond:
                    self.seen.clear()
                    self.lost.clear()
                    self.up_before = frozenset()
                self.hub.changed()
                if self.opener is not None:
                    return
                time.sleep(3.0)


# ---------------------------------------------------------------------------
# Hubben: all gemensam status
# ---------------------------------------------------------------------------
class Hub:
    def __init__(self, topo):
        self.topo = topo
        self.cond = threading.Condition(threading.RLock())
        self.version = 0
        self.alarms = {}  # nod-id -> {"until": tid, "origin": str}
        self.removed = set()  # noder som dragits bort från sin plats (grop på kartan)
        self.boards = []
        self.events = deque(maxlen=300)
        self.last_change = 0.0
        self.echo = False  # --echo: skriv ut kortens Serial-rader i terminalen
        self.echo_all = False  # --echo-all: även bryggans HELLO och oförändrade STATUS-rader

    # --- hjälp ---
    def changed(self):
        with self.cond:
            self.version += 1
            self.last_change = time.monotonic()
            self.cond.notify_all()

    def log(self, text, kind="info"):
        with self.cond:
            self.events.appendleft(
                {"t": time.strftime("%H:%M:%S"), "kind": kind, "text": text}
            )
            self.version += 1
            self.cond.notify_all()

    def node_name(self, i):
        n = self.topo.nodes.get(i)
        return f"nod {i}" + (f" ({n['name']})" if n else "")

    def console_loop(self):
        """--echo: rader från terminalen skickas till korten, som i Serial Monitor. "8:b" = bara till nod 8."""
        for raw in sys.stdin:
            text = raw.strip()
            if not text:
                continue
            target, sep, cmd = text.partition(":")
            if sep and target.strip().isdigit():
                board = self.board_for(int(target))
                if board is None:
                    print(f"Inget anslutet kort är nod {target.strip()}", flush=True)
                else:
                    board.write(cmd.strip() + "\n")
            else:
                self.to_boards(text + "\n")

    def board_for(self, node_id):
        for b in self.boards:
            if b.connected and b.node_id == node_id:
                return b
        return None

    def to_boards(self, text, skip=None):
        for b in self.boards:
            if b.connected and b is not skip:
                b.write(text)

    def radio_board_for(self, node_id):
        """Bryggan om nod node_id är ett riktigt kort som hörts på radion (men inte är sladdkopplat)."""
        for b in self.boards:
            if getattr(b, "is_bridge", False) and node_id in b.radio_nodes:
                return b
        return None

    # --- larm från radionätet (via bryggnoden), redan kontrollerade (HMAC, dubblett, eko) ---
    def on_radio(self, bridge, command, sender, kid):
        with self.cond:
            if sender not in self.topo.nodes:
                self.log(f"Radio: larm från okänd nod {sender} (K-ID {kid}) ignoreras", "varning")
                return
            via = "radio" if kid != BridgeBoard.BRIDGE_ID else "radio, annan brygga"
            if command == alarmcodec.CMD_ALERT:
                if sender not in self.alarms:
                    self.alarms[sender] = {"until": time.monotonic() + ALARM_S, "origin": via}
                    self.log(f"Larm från {self.node_name(sender)} ({via}, K-ID {kid})", "larm")
            elif command == alarmcodec.CMD_CANCEL:
                if sender in self.alarms:
                    del self.alarms[sender]
                    self.log(f"Larmet från {self.node_name(sender)} är slut (avstängt, {via})", "info")
            self.changed()

    # --- händelser från korten ---
    def on_line(self, board, line):
        if not line:
            return
        if self.echo:
            who = (
                f"nod {board.node_id}"
                if board.node_id is not None
                else os.path.basename(board.label.split()[0])
            )
            now = time.time()
            stamp = time.strftime("%H:%M:%S", time.localtime(now)) + f".{int(now % 1 * 1000):03d}"
            print(f"{stamp} [{who}] {line}", flush=True)
        if not line.startswith("EVT "):
            if line.startswith(("VARNING", "INGEN VAG", "OBS")):
                self.log(f"{board.label}: {line}", "varning")
            elif line.startswith(("Nodens tillstand:", "Tekniskt fel")):
                self.log(f"{board.label}: {line}", "info")
            return
        parts = line.split()
        name = parts[1] if len(parts) > 1 else ""
        try:
            nid = int(parts[2]) if len(parts) > 2 else None
        except ValueError:
            nid = None
        extra = parts[3] if len(parts) > 3 else ""

        with self.cond:
            if name == "HELLO":
                board.node_id = nid
                board.connected = True
                self.log(f"Kortet på {board.label} är {self.node_name(nid)}", "info")
                if nid in self.removed:  # noden är borttagen i simuleringen: kortet visar gult
                    board.write("u\n")
                for aid, a in list(
                    self.alarms.items()
                ):  # ge kortet de larm det missat (t.ex. efter omstart)
                    if aid != nid:
                        board.write(f"a{aid}\n")
            elif name == "STATE":
                if extra and extra != "-":
                    for s in extra.split(","):
                        if (
                            s.isdigit()
                            and int(s) not in self.alarms
                            and int(s) in self.topo.nodes
                        ):
                            self.alarms[int(s)] = {
                                "until": time.monotonic() + ALARM_S,
                                "origin": f"kort {board.label}",
                            }
            elif name == "ALARM_ON" and nid in self.topo.nodes:
                if extra != "sim" and nid not in self.alarms:
                    self.alarms[nid] = {
                        "until": time.monotonic() + ALARM_S,
                        "origin": extra or "kort",
                    }
                    self.log(
                        f"Larm från {self.node_name(nid)} ({'knapp på kortet' if extra == 'own' else 'radio' if extra == 'radio' else extra})",
                        "larm",
                    )
            elif name == "ALARM_OFF" and nid in self.topo.nodes:
                if extra != "sim" and nid in self.alarms:
                    del self.alarms[nid]
                    self.log(
                        f"Larmet från {self.node_name(nid)} är slut ({'avstängt' if extra in ('own', 'radio') else extra})",
                        "info",
                    )
            elif name == "CANCEL_START":
                self.log(
                    f"{self.node_name(nid)} stänger av sitt larm (X blinkar)", "info"
                )
            elif name == "SIGNAL":
                board.signal = extra
                board.signal_since = time.monotonic()
            self.changed()

    # --- kommandon från webbläsaren ---
    def remove(self, nid):
        """Drar bort en nod från sin plats: den kan inte larma och tar inte emot larm. I simuleringen går vägen
        ut inte längre genom platsen (som vid fara, men utan larm). Har noden ett riktigt kort får kortet
        kommandot u och visar gult. Övriga kort vet inte om borttagningen (de har ingen grannkontroll), så deras
        förväntade lampor räknas som om noden fanns kvar."""
        if nid not in self.topo.nodes:
            return False
        with self.cond:
            if nid in self.removed:
                return True
            self.removed.add(nid)
            board = self.board_for(nid)
            if board is not None:  # kortet visar gult: noden saknas
                board.write("u\n")
                self.log(f"Kortet för {self.node_name(nid)} visar gult (noden saknas)", "info")
            if nid in self.alarms:
                del self.alarms[nid]
                self.to_boards(f"d{nid}\n")
            self.log(
                f"{self.node_name(nid)} borttagen från sin plats (platsen är ledig)",
                "info",
            )
            self.changed()
            return True

    def restore(self, nid):
        if nid not in self.topo.nodes:
            return
        with self.cond:
            if nid in self.removed:
                self.removed.discard(nid)
                board = self.board_for(nid)
                if board is not None:
                    board.write("v\n")
                self.log(f"{self.node_name(nid)} satt tillbaka på sin plats", "info")
                self.changed()

    def click(self, nid):
        if nid not in self.topo.nodes or nid in self.removed:
            return
        with self.cond:
            real = self.board_for(nid)
            if real is not None:  # riktigt kort: tryck på dess knapp
                self.log(f"Tryck på knappen på kortet ({self.node_name(nid)})", "info")
                real.write("b\n")
                return
            if self.radio_board_for(nid) is not None:  # riktigt kort på radion: simulatorn får inte larma i dess namn
                self.log(f"{self.node_name(nid)} är ett riktigt kort i radionätet. Tryck på knappen på kortet.", "varning")
                return
            if nid in self.alarms:  # virtuell nod: stäng av
                del self.alarms[nid]
                self.log(
                    f"Larm från {self.node_name(nid)} avstängt (simulerat)", "info"
                )
                self.to_boards(f"d{nid}\n")
            else:
                self.alarms[nid] = {
                    "until": time.monotonic() + ALARM_S,
                    "origin": "simulerad",
                }
                self.log(f"Larm från {self.node_name(nid)} (simulerat)", "larm")
                self.to_boards(f"a{nid}\n")
            self.changed()

    def clear(self):
        with self.cond:
            self.alarms.clear()
            self.to_boards("c\n")
            self.log("Alla larm rensade", "info")
            self.changed()

    def expire_loop(self):
        while True:
            time.sleep(1.0)
            now = time.monotonic()
            with self.cond:
                gone = [i for i, a in self.alarms.items() if now > a["until"] + 3]
                for i in gone:
                    del self.alarms[i]
                    self.log(f"Larmet från {self.node_name(i)} gick ut (5 min)", "info")
                if gone:
                    self.changed()

    # --- tillstånd till webbläsaren ---
    def snapshot(self):
        with self.cond:
            now = time.monotonic()
            radio = {}  # nod -> True (hörs) / False (tappad) på radion, från anslutna bryggor ("hörs" vinner)
            status = {}  # nod -> senaste statusmeddelanden via bryggan
            for b in self.boards:
                if getattr(b, "is_bridge", False) and b.connected:
                    for nid, up in b.radio_status(now).items():
                        radio[nid] = radio.get(nid, False) or up
                    for nid, st in b.status.items():
                        status.setdefault(nid, {}).update(st)
            # tappade kort (hördes förut, hörs inte längre): osäker väg. Korten gör likadant (PEER_LOST i
            # NodeController), så de går inte heller dit.
            lost = {nid for nid, up in radio.items() if up is False}
            # simuleringen: borttagna och tappade noder går inte att passera (som vid fara, men de larmar inte)
            res = routing.compute(self.topo, set(self.alarms), self.removed | lost)
            # korten vet inget om borttagna noder, men de vet vilka som tappats på radion
            res_boards = routing.compute(self.topo, set(self.alarms), lost)
            nodes = []
            for i in self.topo.order:
                n = self.topo.nodes[i]
                r = res[i]
                board = self.board_for(i)
                expected = "YELLOW" if i in self.removed else lampview.board_signal(self.topo, res_boards, i)  # GREEN, YELLOW, X eller OFF
                match = None
                if (
                    board is not None
                    and board.signal is not None
                    and now - self.last_change > MATCH_GRACE_S
                    and now - board.signal_since > 0
                ):
                    match = board.signal == expected
                gone = i in self.removed or i in lost
                if gone:
                    r = {"mode": "OFF", "next": None, "dm": 0}
                path = (
                    routing.path_of(res, i)
                    if (r["mode"] in ("LEFT", "RIGHT") and not gone)
                    else []
                )
                meters = r["dm"] / 10.0
                if (
                    r["mode"] == "X" and not gone
                ):  # vägen ut för den som står vid larmet (noden visar ändå X)
                    path, dm = routing.escape(self.topo, self.alarms, i, res)
                    meters = dm / 10.0
                nodes.append(
                    {
                        "id": i,
                        "name": n["name"],
                        "floor": n["floor"],
                        "x": n["x"],
                        "y": n["y"],
                        "exit_dir": n.get("exit_dir", "down"),
                        "mode": r["mode"],
                        "next": r["next"],
                        "meters": meters,
                        "path": path,
                        "removed": i in self.removed,
                        "lost": i in lost and i not in self.removed,  # tappad på radion: visas som borta
                        "real": board is not None,
                        "real_signal": board.signal if board is not None else None,
                        "match": match,
                        "radio": radio.get(i),  # True = kortet hörs på radion, False = tappat, None = aldrig hört
                        "status": status.get(i),  # {"node", "empty", "passage"} från kortets statusmeddelanden, None = inga
                        "view": None if gone else lampview.view(self.topo, res, i),
                        "pair": lampview.partner(self.topo, i) is not None,
                    }
                )
            return {
                "version": self.version,
                "alarms": sorted(self.alarms),
                "nodes": nodes,
                "links": sorted(
                    {
                        tuple(sorted((a, b)))
                        for a, b, _, _ in self.topo.edges
                        if self.topo.nodes[a]["floor"] != self.topo.nodes[b]["floor"]
                    }
                ),  # trapphus mellan våningar
                "boards": [
                    {
                        "label": b.label,
                        "node_id": b.node_id,
                        "connected": b.connected,
                        "signal": b.signal,
                        "bridge": getattr(b, "is_bridge", False),
                        "radio_nodes": sorted(getattr(b, "radio_nodes", ())),
                        "linked": sorted(n for n, up in b.radio_status(now).items() if up) if getattr(b, "is_bridge", False) else [],
                    }
                    for b in self.boards
                ],
                "events": list(self.events)[:60],
            }


# ---------------------------------------------------------------------------
# HTTP
# ---------------------------------------------------------------------------
def make_handler(hub):
    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *a):
            pass

        def _send(self, code, body, ctype):
            if isinstance(body, str):
                body = body.encode()
            self.send_response(code)
            self.send_header("Content-Type", ctype)
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(body)

        def _file(self, path, ctype):
            try:
                with open(path, "rb") as f:
                    self._send(200, f.read(), ctype)
            except OSError:
                self._send(404, "saknas", "text/plain; charset=utf-8")

        def do_GET(self):
            if self.path in ("/", "/index.html"):
                self._file(
                    os.path.join(ROOT, "sim", "web", "index.html"),
                    "text/html; charset=utf-8",
                )
            elif self.path == "/karta.png":
                ren = os.path.join(
                    ROOT, "docs", "karta_ren.png"
                )  # kartan utan trianglar och kryss
                self._file(
                    ren
                    if os.path.exists(ren)
                    else os.path.join(ROOT, "docs", "karta.png"),
                    "image/png",
                )
            elif self.path == "/lamps.json":
                self._file(os.path.join(ROOT, "sim", "lamps.json"), "application/json")
            elif self.path == "/api/state":
                self._send(200, json.dumps(hub.snapshot()), "application/json")
            elif self.path == "/api/stream":
                self._stream()
            else:
                self._send(404, "saknas", "text/plain; charset=utf-8")

        def _stream(self):
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Connection", "close")
            self.end_headers()
            self.close_connection = True
            try:
                while True:
                    self.wfile.write(
                        ("data: " + json.dumps(hub.snapshot()) + "\n\n").encode()
                    )
                    self.wfile.flush()
                    with hub.cond:
                        hub.cond.wait(
                            timeout=1.0
                        )  # ny status direkt, annars en gång per sekund
            except (BrokenPipeError, ConnectionResetError, OSError):
                return

        def do_POST(self):
            try:
                n = int(self.headers.get("Content-Length", "0"))
                data = json.loads(self.rfile.read(n) or b"{}") if n else {}
            except (ValueError, OSError):
                return self._send(400, '{"error":"ogiltig JSON"}', "application/json")
            if self.path == "/api/click":
                nid = data.get("id")
                if not isinstance(nid, int):
                    return self._send(400, '{"error":"id saknas"}', "application/json")
                hub.click(nid)
                self._send(200, '{"ok":true}', "application/json")
            elif self.path in ("/api/remove", "/api/restore"):
                nid = data.get("id")
                if not isinstance(nid, int):
                    return self._send(400, '{"error":"id saknas"}', "application/json")
                ok = (
                    hub.remove(nid)
                    if self.path == "/api/remove"
                    else (hub.restore(nid) or True)
                )
                self._send(200, json.dumps({"ok": bool(ok)}), "application/json")
            elif self.path == "/api/clear":
                hub.clear()
                self._send(200, '{"ok":true}', "application/json")
            else:
                self._send(404, '{"error":"saknas"}', "application/json")

    return Handler


class Server(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def build(args_ports, args_exec, topo_path=None, bridge=None, key=None, bridge_opener=None):
    hub = Hub(routing.Topology(topo_path or os.path.join(ROOT, "topology.json")))
    for p in args_ports:
        hub.boards.append(SerialBoard(hub, p))
    for c in args_exec:
        hub.boards.append(ProcBoard(hub, c))
    if bridge:
        if key is None:
            raise ValueError("--bridge kräver GROUP_KEY")
        hub.boards.append(BridgeBoard(hub, bridge, key, opener=bridge_opener))
    return hub


def start(hub, host, port):
    threading.Thread(target=hub.expire_loop, daemon=True).start()
    for b in hub.boards:
        b.start()
    srv = Server((host, port), make_handler(hub))
    threading.Thread(target=srv.serve_forever, daemon=True).start()
    return srv


def main():
    ap = argparse.ArgumentParser(description="resQ-simulator")
    ap.add_argument(
        "--port",
        action="append",
        default=[],
        help="seriell port till ett kort, t.ex. COM3 eller /dev/ttyUSB0 (kan anges flera gånger)",
    )
    ap.add_argument(
        "--exec", action="append", default=[], help="kör en nod som datorprogram (test)"
    )
    ap.add_argument("--http", type=int, default=8000, help="webbport (standard 8000)")
    ap.add_argument(
        "--echo",
        action="store_true",
        help="skriv ut kortens Serial-text i terminalen och skicka det du skriver till korten "
        "(från bryggan bara ändringar: HELLO och oförändrad STATUS visas inte)",
    )
    ap.add_argument(
        "--echo-all",
        action="store_true",
        help="som --echo, men visa varje rad från bryggan (även HELLO varannan sekund och STATUS var 30:e)",
    )
    ap.add_argument(
        "--host",
        default="127.0.0.1",
        help="adress att lyssna på (standard bara den här datorn)",
    )
    ap.add_argument(
        "--bridge",
        default=None,
        help="seriell port till bryggnoden (K-ID 32, pio run -e bridge). Nyckeln läses ur .env (GROUP_KEY)",
    )
    a = ap.parse_args()
    key = None
    if a.bridge:
        key, err = alarmcodec.load_group_key(ROOT)
        if err:
            sys.exit(f"--bridge: {err}")

    if (
        "auto" in a.port
    ):  # hitta ESP32-kort själv (vanliga USB-chip: CP210x, CH340, FTDI, Espressif)
        a.port = [x for x in a.port if x != "auto"]
        try:
            from serial.tools import list_ports

            found = [
                p.device
                for p in list_ports.comports()
                if p.vid in (0x10C4, 0x1A86, 0x0403, 0x303A) and p.device not in a.port
            ]
        except ImportError:
            sys.exit("--port auto kräver pyserial: pip install pyserial")
        if not found:
            print(
                "Hittade inget ESP32-kort på USB. Sitter sladden i? (Prova annars --port <port> för hand.)"
            )
        else:
            print("Hittade kort på:", ", ".join(found))
        a.port += found

    hub = build(a.port, a.exec, bridge=a.bridge, key=key)
    if a.bridge:
        print(f"Bryggnod på {a.bridge}: virtuella noder larmar riktiga kort över Grupp K:s radionät.")
    if not a.port and not a.exec and not a.bridge:
        print("Inget kort anslutet: alla noder är virtuella (bara simulering).")
        try:
            from serial.tools import list_ports

            ports = [p.device for p in list_ports.comports()]
            if ports:
                print(
                    "Hittade serieportar:",
                    ", ".join(ports),
                    " (koppla med --port <port>)",
                )
        except ImportError:
            print(
                "Vill du koppla ett riktigt kort? pip install pyserial, och kör sedan med --port <port>"
            )
    hub.echo = a.echo or a.echo_all
    hub.echo_all = a.echo_all
    start(hub, a.host, a.http)
    if hub.echo:
        threading.Thread(target=hub.console_loop, daemon=True).start()
        print("--echo: kortens text visas här. Skriv t.ex. s, a9 eller b + Enter (8:b = bara nod 8).")
    print(f"Öppna http://{a.host}:{a.http}   (Ctrl+C avslutar)")
    try:
        while True:
            time.sleep(3600)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
