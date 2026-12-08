#!/usr/bin/env python3
"""
Testar bryggnoden i simulatorn (BridgeBoard i sim/server.py) utan hårdvara.

Del 1: bryggprotokollet mot en låtsas-serieport (TX-rad vid larm, RX-rad ger larm, HMAC-fel ignoreras,
       dubbletter och ekon ignoreras, upprepning, avstängning).
Del 2: hela vägen simulator -> brygga -> "radio" -> nod -> "radio" -> brygga -> simulator, med en riktig
       NodeController + CommRadio + låtsas-K (host_test/comm_node_host). Noden är dessutom sladdkopplad
       (EVT-rader) så att simulatorns jämförelse av lamporna (MATCH_GRACE_S) kan kontrolleras, men den får
       INGA a/d/c-kommandon över sladden: larmen måste komma via radion.

Skriver en RESULT-rad per testfall (HT-COM-2x) och en summering.   python3 sim/test_bridge.py
"""
import contextlib
import http.client
import io
import json
import os
import queue
import subprocess
import sys
import threading
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "sim"))
import server  # noqa: E402
import alarmcodec  # noqa: E402

KEY = bytes.fromhex("1032547698BADCFE0123456789ABCDEF")  # samma testnyckel som comm_node_host.cpp
OTHER_KEY = bytes(16)

checks = fails = 0
case_checks = case_fails = 0
cases = cases_failed = 0


def check(cond, msg):
    global checks, fails, case_checks, case_fails
    checks += 1
    case_checks += 1
    if not cond:
        fails += 1
        case_fails += 1
        print("FEL:", msg, flush=True)


def begin():
    global case_checks, case_fails
    case_checks = case_fails = 0


def end(cid, title):
    global cases, cases_failed
    cases += 1
    if case_fails:
        cases_failed += 1
    print(f"RESULT {cid} {'FAIL' if case_fails else 'PASS'} {case_checks} kontroller, {case_fails} fel  {title}", flush=True)


class FakeSerial:
    """Låtsas-serieport: write() samlar rader, read() lämnar ut det som feed() har lagt in."""

    def __init__(self, on_write=None):
        self.lines = []
        self.incoming = queue.Queue()
        self.on_write = on_write
        self.closed = False

    def write(self, data):
        for line in data.decode().splitlines():
            self.lines.append(line)
            if self.on_write:
                self.on_write(line)

    def feed(self, line):
        self.incoming.put((line + "\n").encode())

    def read(self, n):
        if self.closed:
            raise OSError("stängd")
        try:
            return self.incoming.get(timeout=0.05)
        except queue.Empty:
            return b""

    def tx_packets(self):
        return [bytes.fromhex(x[3:]) for x in self.lines if x.startswith("TX ")]


def make_hub(key=KEY):
    hub = server.build([], [], bridge="fake", key=key)
    bridge = hub.boards[-1]
    ser = FakeSerial()
    bridge.ser = ser
    bridge.connected = True
    return hub, bridge, ser


def rx_line(kid, pkt):
    return f"RX {kid} {pkt.hex().upper()}"


# ---------------------------------------------------------------------------------------------------
# Del 1: protokollet
# ---------------------------------------------------------------------------------------------------
def test_tx_on_click():
    begin()
    hub, bridge, ser = make_hub()
    hub.click(9)
    pk = ser.tx_packets()
    check(len(pk) == 1, f"ett klick ska ge en TX-rad, gav {ser.lines}")
    codec = alarmcodec.AlarmCodec(KEY)
    r = codec.decode(pk[0]) if pk else None
    check(r is not None and r[0] == alarmcodec.CMD_ALERT and r[1] == 9, f"TX ska vara ALERT från nod 9 signerad med nyckeln: {r}")
    check(r is not None and r[2] != 0, "nonce får inte vara 0")
    check(len(ser.lines[0]) == 3 + 28, f"TX-raden ska vara 'TX ' + 28 hex: {ser.lines[0]!r}")
    hub.click(9)
    pk = ser.tx_packets()
    r2 = codec.decode(pk[1]) if len(pk) > 1 else None
    check(r2 is not None and r2[0] == alarmcodec.CMD_CANCEL and r2[1] == 9, "andra klicket ska ge CANCEL från nod 9")
    check(hub.alarms == {}, "larmet ska vara avstängt i simuleringen")
    end("HT-COM-21", "virtuellt larm och avstängning ger signerade TX-rader till bryggan")


def test_rx_applies():
    begin()
    hub, bridge, ser = make_hub()
    pkt = alarmcodec.sign(KEY, alarmcodec.CMD_ALERT, 7, 1234)
    bridge.handle_line(rx_line(11, pkt))  # nod 7 = K-ID 11
    check(7 in hub.alarms and hub.alarms[7]["origin"] == "radio", f"RX ska ge larm från nod 7: {hub.alarms}")
    check(7 in bridge.radio_nodes, "nod 7 skickade sitt eget larm (K-ID 11): ska räknas som riktigt kort")
    check(ser.tx_packets() == [], f"ett larm från radion får inte skickas tillbaka: {ser.lines}")
    snap = hub.snapshot()
    check(snap["alarms"] == [7], f"snapshot ska visa larm 7: {snap['alarms']}")
    hub.click(7)  # riktigt kort på radion: simulatorn får inte larma/stänga av i dess namn
    check(ser.tx_packets() == [] and 7 in hub.alarms, "klick på ett riktigt radiokort ska inte skicka något")
    pkt_off = alarmcodec.sign(KEY, alarmcodec.CMD_CANCEL, 7, 1235)
    bridge.handle_line(rx_line(11, pkt_off))
    check(7 not in hub.alarms, "CANCEL via radio ska stänga av larmet")
    pkt_b = alarmcodec.sign(KEY, alarmcodec.CMD_ALERT, 15, 999)
    bridge.handle_line(rx_line(32, pkt_b))  # från en annan brygga: avsändaren ur paketet
    check(15 in hub.alarms and 15 not in bridge.radio_nodes, "larm via annan brygga: nod 15 larmar, men är inte ett riktigt kort")
    end("HT-COM-22", "RX-rad ger larm/avstängning i simuleringen, avsändaren ur paketet, inget skickas tillbaka")


def test_bad_hmac():
    begin()
    hub, bridge, ser = make_hub()
    good = alarmcodec.sign(KEY, alarmcodec.CMD_ALERT, 4, 777)
    for i in range(len(good)):
        for bit in (0, 7):
            bad = bytearray(good)
            bad[i] ^= 1 << bit
            bridge.handle_line(rx_line(8, bytes(bad)))
    check(hub.alarms == {}, f"ändrade paket får inte ge larm: {hub.alarms}")
    bridge.handle_line(rx_line(8, alarmcodec.sign(OTHER_KEY, alarmcodec.CMD_ALERT, 4, 778)))
    check(hub.alarms == {}, "fel nyckel får inte ge larm")
    for junk in ["RX", "RX 8", "RX x " + good.hex(), "RX 8 zz", "RX 8 " + good.hex()[:-2], "RX 8 " + good.hex() + "00", "TXOK", "skräp"]:
        bridge.handle_line(junk)
    check(hub.alarms == {}, "felaktiga rader får inte ge larm")
    check(bridge.stats["bad"] >= 28 + 1, f"avvisade paket ska räknas: {bridge.stats}")
    bridge.handle_line(rx_line(8, good))
    check(4 in hub.alarms, "det oförändrade paketet ska fortfarande godkännas")
    end("HT-COM-23", "RX med fel HMAC, fel nyckel eller trasig rad ignoreras")


def test_duplicates_and_echo():
    begin()
    hub, bridge, ser = make_hub()
    pkt = alarmcodec.sign(KEY, alarmcodec.CMD_ALERT, 12, 4444)
    for _ in range(3):
        bridge.handle_line(rx_line(16, pkt))
    check(bridge.stats["rx"] == 1 and bridge.stats["dup"] == 2, f"tre kopior ska ge ett larm: {bridge.stats}")
    hub.clear()  # rensar lokalt; larmet kom från radio, så inget CANCEL skickas
    check(ser.tx_packets() == [], "rensning av radiolarm ska inte skicka CANCEL i nodens namn")
    bridge.handle_line(rx_line(16, pkt))
    check(12 not in hub.alarms, "uppspelning av ett gammalt paket får inte ge larmet igen")
    # eko: simulatorns eget paket kommer tillbaka från radion
    hub.click(9)
    own_alert = ser.tx_packets()[-1]
    hub.click(9)  # stäng av
    bridge.handle_line(rx_line(32, own_alert))
    check(9 not in hub.alarms, "eget ALERT som kommer tillbaka (eko) får inte tända larmet igen")
    check(bridge.stats["echo"] == 1, f"ekot ska räknas: {bridge.stats}")
    hub.click(9)
    own_alert2 = ser.tx_packets()[-1]
    n_tx = len(ser.tx_packets())
    bridge.handle_line(rx_line(13, own_alert2))
    check(len(ser.tx_packets()) == n_tx, "ett eko får inte ge en ny TX-rad")
    end("HT-COM-24", "dubbletter, uppspelning och ekon av egna paket ignoreras")


def test_repeat_and_clear():
    begin()
    hub, bridge, ser = make_hub()
    hub.click(3)
    hub.click(9)
    t0 = time.monotonic()
    bridge.tick(t0 + 5)
    check(len(ser.tx_packets()) == 2, "inget nytt före 10 s")
    bridge.tick(t0 + 10.5)
    pk = ser.tx_packets()
    check(len(pk) == 4, f"efter 10 s ska båda larmen skickas igen: {len(pk)}")
    codec = alarmcodec.AlarmCodec(KEY)
    senders = sorted(codec.decode(p)[1] for p in pk[2:])
    check(senders == [3, 9], f"upprepningen ska gälla nod 3 och 9: {senders}")
    check(len({p for p in pk}) == 4, "varje upprepning ska ha ett nytt nonce")
    hub.clear()
    pk = ser.tx_packets()
    cancels = [codec.decode(p) for p in pk[4:]]
    check(sorted(c[1] for c in cancels if c and c[0] == alarmcodec.CMD_CANCEL) == [3, 9], "rensa ska stänga av båda virtuella larmen")
    bridge.tick(t0 + 10.5 + 2.5)
    pk2 = ser.tx_packets()
    check(len(pk2) == len(pk) + 2, "avstängningen ska skickas en gång till efter 2 s")
    bridge.tick(t0 + 30)
    check(len(ser.tx_packets()) == len(pk2), "inga fler sändningar när inget larm är aktivt")
    end("HT-COM-25", "virtuella larm upprepas var 10:e sekund, avstängning skickas två gånger")


def test_ready_and_link():
    begin()
    hub, bridge, ser = make_hub()
    bridge.connected = False
    hub.click(6)  # bryggan inte redo: inget skickas än
    check(ser.tx_packets() == [], "inget får skickas innan bryggan är redo")
    bridge.handle_line("BRIDGE READY 32 MAC 00:00:00:00:00:00")
    pk = ser.tx_packets()
    check(len(pk) == 1 and alarmcodec.AlarmCodec(KEY).decode(pk[0])[1] == 6, "när bryggan blir redo ska pågående virtuella larm skickas")
    bridge.handle_line("LINK 9 down")
    bridge.handle_line("LINK 32 up")
    texts = [e["text"] for e in hub.events]
    check(any("K-ID 9 (nod 5) tappad" in t for t in texts), f"LINK ska loggas med nodnummer: {texts[:3]}")
    bridge.handle_line("ERR fel langd (ska vara 28 hex)")
    check(bridge.stats["err"] == 1, "ERR-rad ska räknas")
    end("HT-COM-26", "BRIDGE READY skickar pågående larm, LINK och ERR loggas")


def test_hello_rings():
    begin()
    hub, bridge, ser = make_hub()

    def radio():
        return {n["id"]: n["radio"] for n in hub.snapshot()["nodes"]}

    check(all(v is None for v in radio().values()), "innan något hörts ska ingen nod ha ring")
    bridge.handle_line("HELLO 14")  # nod 10
    bridge.handle_line("HELLO 12")  # nod 8
    bridge.handle_line("HELLO 3")  # K:s kort: inte en av våra noder
    bridge.handle_line("HELLO 32")  # bryggan själv
    r = radio()
    check(r[10] is True and r[8] is True and r[1] is None, f"HELLO ska ge grön ring på nod 10 och 8: {r}")
    check(next(b for b in hub.snapshot()["boards"] if b["bridge"])["linked"] == [8, 10], "bryggan ska lista uppkopplade noder")
    texts = [e["text"] for e in hub.events]
    check(any("uppkopplad (K-ID 14)" in t for t in texts), f"uppkopplingen ska loggas: {texts[:3]}")
    v = hub.version
    bridge.handle_line("HELLO 14")
    check(hub.version == v, "en HELLO till från en uppkopplad nod ska inte rita om")
    t0 = time.monotonic()
    bridge._on_hello(14, t0 + 5)  # nod 10 hörs fortfarande, nod 8 tystnar
    bridge.tick(t0 + 8)
    st = bridge.radio_status(t0 + 8)
    check(st.get(10) is True and st.get(8) is False, f"efter 7 s utan HELLO ska nod 8 vara tappad: {st}")
    check(any("Dörr plan 3" in t and "hörs inte längre" in t for t in (e["text"] for e in hub.events)), "tappad nod ska loggas")
    bridge._on_hello(12, t0 + 9)
    check(bridge.radio_status(t0 + 9).get(8) is True, "nod 8 ska bli grön igen när den hörs")
    bridge.handle_line("LINK 14 down")
    check(radio()[10] is False, "LINK down från K ska ge tappad nod direkt")
    end("HT-COM-28", "HELLO ger grön ring, tystnad i 7 s eller LINK down ger grå ring, K:s kort och bryggan ignoreras")


def test_status_lines():
    begin()
    hub, bridge, ser = make_hub()

    def status():
        return {n["id"]: n["status"] for n in hub.snapshot()["nodes"]}

    check(all(v is None for v in status().values()), "innan något hörts ska ingen nod ha status")
    bridge.handle_line("STATUS 11 3 01")  # nod 7 aktiv
    bridge.handle_line("STATUS 11 2 02")  # nod 7 upptaget
    bridge.handle_line("STATUS 12 4 2C01")  # nod 8: 300 personer
    s = status()
    check(s[7] == {"node": "aktiv", "empty": "upptaget"}, f"nod 7: {s[7]}")
    check(s[8] == {"passage": 300}, f"nod 8: {s[8]}")
    v = hub.version
    bridge.handle_line("STATUS 11 3 01")
    check(hub.version == v, "samma status igen (var 30:e sekund) ska inte rita om")
    bridge.handle_line("STATUS 11 3 00")
    check(status()[7]["node"] == "fel", "ändring till fel ska synas")
    check(any("nodstatus fel" in e["text"] and e["kind"] == "varning" for e in hub.events), "fel ska loggas som varning")
    bad = bridge.stats["bad"]
    for line in ("STATUS 3 3 01", "STATUS 32 3 01"):  # K:s kort och bryggan: inte våra noder
        bridge.handle_line(line)
    for line in ("STATUS 11 3 07", "STATUS 11 4 01", "STATUS 11 9 01", "STATUS 11 3 XY"):  # ogiltiga
        bridge.handle_line(line)
    check(bridge.stats["bad"] == bad + 4, f"ogiltiga statusrader ska räknas som bad: {bridge.stats}")
    check(status()[7] == {"node": "fel", "empty": "upptaget"}, "ogiltiga rader ska inte ändra statusen")
    check(not ser.lines, f"statusrader ska inte skicka något till bryggan: {ser.lines}")
    d = bridge.describe
    check(d("STATUS 11 3 01") == "nod 7: aktiv" and d("STATUS 11 3 00") == "nod 7: fel", "läsbar NODE_STATUS")
    check(d("STATUS 11 2 02") == "nod 7: närvaro upptaget" and d("STATUS 12 4 2C01") == "nod 8: 300 personer", "läsbar EMPTY/PASSAGE")
    check(d("RX 11 0207498A9246693565F4FDBC7E6B") == "avstängning från nod 7 (via nod 7)", f"läsbar RX: {d('RX 11 0207498A9246693565F4FDBC7E6B')}")
    check(d("HELLO 11") == "nod 7 hörs" and d("LINK 11 down") == "nod 7 tappad" and d("TXOK") == "", "läsbar HELLO/LINK, inget för TXOK")
    check(d("STATUS 11 3 XY") == "ogiltig rad", "trasig rad")
    end("HT-COM-33", "STATUS-rader från bryggan visas per nod (aktiv/fel, tomt/upptaget, personer), ogiltiga ignoreras")


def test_echo_quiet():
    begin()

    def run(echo_all):
        hub, bridge, ser = make_hub()
        hub.echo, hub.echo_all = True, echo_all
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            t0 = time.monotonic()
            bridge.handle_line("HELLO 11")
            bridge.handle_line("HELLO 11")
            bridge.handle_line("STATUS 11 3 01")
            bridge.handle_line("STATUS 11 3 01")  # samma igen (var 30:e sekund)
            bridge.handle_line("STATUS 11 3 00")  # ändring
            bridge.handle_line("TXOK")
            bridge.tick(t0 + 8)  # 7 s utan HELLO: nod 7 hörs inte längre
        return out.getvalue().splitlines()

    q = run(False)
    check(not any("] HELLO" in x for x in q), f"--echo ska inte visa HELLO: {q}")
    check(sum("STATUS 11 3 01" in x for x in q) == 1, f"oförändrad STATUS ska visas en gång: {q}")
    check(any("STATUS 11 3 00" in x and "nod 7: fel" in x for x in q), f"ändrad STATUS ska visas: {q}")
    check(any("nod 7 är uppkopplad" in x for x in q) and any("nod 7 hörs inte längre" in x for x in q),
          f"uppkopplad och försvunnen ska visas: {q}")
    check(any("TXOK" in x for x in q), "övriga rader ska visas")
    a = run(True)
    check(sum("] HELLO 11" in x for x in a) == 2 and sum("STATUS 11 3 01" in x for x in a) == 2,
          f"--echo-all ska visa varje rad: {a}")
    end("HT-COM-34", "--echo visar bara ändringar (ingen HELLO, oförändrad STATUS en gång, nod uppkopplad/försvunnen), --echo-all allt")


def test_lost_node_blocks_route():
    begin()
    hub, bridge, ser = make_hub()
    hub.click(3)  # vänster trapphus larmar: nod 7 går via hallen 10
    node = lambda i: next(n for n in hub.snapshot()["nodes"] if n["id"] == i)
    check(node(7)["next"] == 10, f"före: nod 7 ska gå via 10: {node(7)}")
    bridge.handle_line("HELLO 14")  # nod 10 hörs
    check(not node(10)["lost"] and node(7)["next"] == 10, "uppkopplad nod påverkar inte vägen")
    bridge.handle_line("LINK 14 down")  # nod 10 tappas
    n10, n7 = node(10), node(7)
    check(n10["lost"] and not n10["removed"] and n10["radio"] is False, f"nod 10 ska visas som tappad: {n10}")
    want = server.routing.compute(hub.topo, {3}, {10})
    check(10 not in n7["path"] and n7["mode"] == want[7]["mode"], f"nod 7 får inte gå via den tappade noden: {n7}")
    for n in hub.snapshot()["nodes"]:
        check(10 not in n["path"], f"ingen väg får gå genom nod 10: nod {n['id']} {n['path']}")
    check(hub.removed == set(), "en tappad nod läggs inte bland de borttagna (går inte att lägga tillbaka med musen)")
    bridge.handle_line("HELLO 14")  # tillbaka
    check(not node(10)["lost"] and node(7)["next"] == 10, "när nod 10 hörs igen ska vägen gå via den som förut")
    end("HT-COM-31", "tappad nod visas som borta och vägarna räknas om utan den (samma som korten), tillbaka när den hörs")


# ---------------------------------------------------------------------------------------------------
# Del 2: hela vägen med en riktig NodeController + CommRadio (låtsas-K)
# ---------------------------------------------------------------------------------------------------
def build_host():
    r = subprocess.run(["sh", os.path.join(ROOT, "host_test", "build_comm_node_host.sh")], capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, r.stderr)
        return None
    return r.stdout.strip().splitlines()[-1]


class RadioWiredBoard(server.Board):
    """comm_node_host som sladdkopplat kort (EVT-rader till hubben) OCH radiokort (AIR-rader via bryggan).
    Över sladden skickas inga larmkommandon (a/d/c): larmen måste komma via radion."""

    def __init__(self, hub, cmd, node_id, air_out):
        super().__init__(hub, "radio+sladd " + cmd)
        self.cmd = cmd
        self.kid = node_id + 4
        self.air_out = air_out  # funktion: paket från noden ut i "luften"
        self.proc = None

    def write(self, text):
        keep = [x for x in text.split("\n") if x and x[0] not in "adc"]
        self.raw("".join(x + "\n" for x in keep))

    def raw(self, text):
        with self.wlock:
            if self.proc and text:
                self.proc.stdin.write(text)
                self.proc.stdin.flush()

    def run(self):
        self.proc = subprocess.Popen([self.cmd, str(self.kid - 4)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                     text=True, bufsize=1)
        self.connected = True
        self.write("h\n")
        for line in self.proc.stdout:
            line = line.strip()
            if line.startswith("AIR "):
                self.air_out(self.kid, line[4:])
            else:
                self.hub.on_line(self, line)
        self.connected = False


def api_state(port):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
    c.request("GET", "/api/state")
    return json.loads(c.getresponse().read())


def api_click(port, nid):
    c = http.client.HTTPConnection("127.0.0.1", port, timeout=5)
    c.request("POST", "/api/click", body=json.dumps({"id": nid}), headers={"Content-Type": "application/json"})
    c.getresponse().read()


def wait(port, pred, t=8):
    t0 = time.time()
    s = None
    while time.time() - t0 < t:
        s = api_state(port)
        if pred(s):
            return True, s
        time.sleep(0.1)
    return False, s


def test_end_to_end(host):
    begin()
    node_id = 3
    holder = {}

    def bridge_to_air(line):  # bryggan skickar TX: noden hör det som ett paket från K-ID 32
        if line.startswith("TX "):
            holder["node"].raw(f"AIR 32 {line[3:]}\n")
            holder["ser"].feed("TXOK")
        elif line == "h":
            holder["ser"].feed("BRIDGE READY 32 MAC 00:00:00:00:00:00")

    ser = FakeSerial(on_write=bridge_to_air)
    holder["ser"] = ser
    hub = server.build([], [], bridge="fake", key=KEY, bridge_opener=lambda: ser)
    bridge = hub.boards[-1]
    node = RadioWiredBoard(hub, host, node_id, lambda kid, hexdata: ser.feed(f"RX {kid} {hexdata}"))
    holder["node"] = node
    hub.boards.insert(0, node)
    srv = server.start(hub, "127.0.0.1", 0)
    port = srv.server_address[1]
    try:
        ok, s = wait(port, lambda s: any(b["node_id"] == node_id for b in s["boards"]) and any(b["bridge"] and b["connected"] for b in s["boards"]))
        check(ok, f"noden och bryggan ska vara anslutna: {s and s['boards']}")

        def node_state(s):
            return next(n for n in s["nodes"] if n["id"] == node_id)

        for alarms in ([9], [9, 15], [15], [8], [8, 10, 12], []):
            current = set(api_state(port)["alarms"])
            for nid in sorted(current ^ set(alarms)):
                api_click(port, nid)
            ok, s = wait(port, lambda s: s["alarms"] == alarms and node_state(s)["match"] is True, t=10)
            ns = node_state(s)
            check(ok, f"larm {alarms}: kortet (via radio) ska visa samma lampa som simuleringen: "
                      f"kortet {ns['real_signal']}, match {ns['match']}, larm {s['alarms']}")
        tx_before = bridge.stats["tx"]
        node.raw("b\n")  # knappen på noden: larmet går ut på radion och tillbaka till simuleringen via bryggan
        ok, s = wait(port, lambda s: node_id in s["alarms"] and node_id in next(b for b in s["boards"] if b["bridge"])["radio_nodes"])
        check(ok, f"knapp på nod {node_id}: larmet ska nå simuleringen via radio och bryggan: {s and s['alarms']}")
        check(bridge.stats["tx"] == tx_before, "larmet från noden får inte skickas tillbaka ut av bryggan")
        check(bridge.stats["rx"] >= 1 and bridge.stats["bad"] == 0, f"bryggans statistik: {bridge.stats}")
        ok, s = wait(port, lambda s: node_state(s)["match"] is True, t=10)
        check(ok, f"efter knapptryck ska kortets lampa stämma: {node_state(s)}")
    finally:
        srv.shutdown()
        if node.proc:
            node.proc.stdin.close()
            node.proc.kill()
        ser.closed = True
    end("HT-COM-27", "hela vägen sim -> brygga -> radio -> nod (CommRadio) och tillbaka: samma lampor som simuleringen")


if __name__ == "__main__":
    test_tx_on_click()
    test_rx_applies()
    test_bad_hmac()
    test_duplicates_and_echo()
    test_repeat_and_clear()
    test_ready_and_link()
    test_hello_rings()
    test_status_lines()
    test_echo_quiet()
    test_lost_node_blocks_route()
    host = build_host()
    if host is None:
        begin()
        check(False, "kunde inte bygga host_test/comm_node_host")
        end("HT-COM-27", "hela vägen (byggfel)")
    else:
        test_end_to_end(host)
    print(f"RESULT test_bridge {'FAIL' if fails else 'PASS'} {cases} testfall ({cases_failed} fel), {checks} kontroller, {fails} fel")
    os._exit(1 if fails else 0)
