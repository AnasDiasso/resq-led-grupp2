#!/usr/bin/env python3
"""
Tester för simulatorn. Kör:  python3 sim/test_sim.py
 1. sim/routing.py ger exakt samma vägval som noden (C++) för alla enskilda larm, par och slumpade grupper.
 2. Hela kedjan: servern + en riktig nodlogik (host_test/node_host, samma C++ som på kortet) via Serial-protokollet:
    klick på virtuell nod, knapptryck på "riktiga kortet", avstängning, rensa, och att kortets lampor
    alltid stämmer med simuleringen.
"""

import http.client
import itertools
import json
import os
import random
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "sim"))
import routing  # noqa: E402
import lampview  # noqa: E402
import server  # noqa: E402

checks = 0


def check(cond, msg):
    global checks
    checks += 1
    if not cond:
        print("FEL:", msg)
        sys.exit(1)


# ---------------------------------------------------------------- 1. routing.py mot C++
subprocess.check_call(
    ["python3", ROOT + "/scripts/gen_topology.py", ROOT], stdout=subprocess.DEVNULL
)
subprocess.check_call(
    [
        "g++",
        "-std=c++11",
        "-I" + ROOT + "/include",
        "-I" + ROOT + "/src",
        ROOT + "/host_test/sim_main.cpp",
        ROOT + "/src/route.cpp",
        "-o",
        "/tmp/sim_routing_cmp",
    ]
)
topo = routing.Topology(os.path.join(ROOT, "topology.json"))
ids = topo.order


def cpp(alarms, lost=()):
    out = subprocess.run(
        ["/tmp/sim_routing_cmp"] + [str(a) for a in sorted(alarms)] + [f"b{b}" for b in sorted(lost)],
        capture_output=True,
        text=True,
        check=True,
    ).stdout.split("\n")
    rows = {}
    for line in out:
        if line:
            i, mode, nxt, m = line.split()
            rows[int(i)] = (mode, nxt, round(float(m) * 10))
    return rows


def same(alarms, lost=()):
    c, p = cpp(alarms, lost), routing.compute(topo, alarms, set(lost))
    for i in ids:
        if i in lost:  # en tappad nod räknar inte bort sig själv (den visas som borta i simuleringen)
            continue
        mode, nxt, dm = c[i]
        r = p[i]
        want_mode = {"NONE": "INGEN"}.get(r["mode"], r["mode"])
        want_next = "-" if r["next"] is None else str(r["next"])
        check(
            (mode, nxt) == (want_mode, want_next)
            and (dm == r["dm"] or mode in ("X", "INGEN")),
            f"larm {sorted(alarms)} nod {i}: C++ {c[i]} != Python {r}",
        )


n = 0
for a in ids:
    same({a})
    n += 1
for a, b in itertools.combinations(ids, 2):
    same({a, b})
    n += 1
random.seed(3)
for _ in range(300):
    same(set(random.sample(ids, random.randint(3, 8))))
    n += 1
print(
    f"OK: routing.py == C++ i {n} larmscenarier (nästa nod, pil och längd för alla noder)"
)

# ---------------------------------------------------------------- 1a. tappade noder (PEER_LOST): samma vägval
n_lost = 0
for a in ids:
    for b in ids:
        if b != a:
            same({a}, {b})
            n_lost += 1
random.seed(5)
for _ in range(300):
    pick = random.sample(ids, random.randint(2, 7))
    k = random.randint(1, len(pick) - 1)
    same(set(pick[:k]), set(pick[k:]))
    n_lost += 1
print(f"OK: routing.py == C++ med tappade noder i {n_lost} scenarier (vägen går aldrig genom en tappad nod)")

# ---------------------------------------------------------------- 1b. hall, dörrar och rum
# Hallen (7, 10, 12) leder till trapphusen. Dörrar (8, 9, 11, 13) och rum (14-18) är inte genomfart.
SCENARIOS = [
    ({3}, 7, [7, 10, 12, 6, 5, 4, "UT"]),  # 1: vänster trapphus stängt
    ({7}, 8, [8, 10, 12, 6, 5, 4, "UT"]),  # 2: hallen vid dörr 1 larmar
    (
        {8, 9},
        14,
        [14, 15, 17, 11, 12, 6, 5, 4, "UT"],
    ),  # 3: båda dörrarna till rum 14 larmar
    ({3}, 13, [13, 6, 5, 4, "UT"]),  # dörr 4 går direkt till trapphuset vid 6
    ({12}, 13, [13, 6, 5, 4, "UT"]),  # ... även när hallen vid 12 larmar
    ({6}, 13, [13, 12, 10, 7, 3, 2, 1, "UT"]),  # trapphuset vid 6 stängt: via hallen
    (
        {7, 18},
        16,
        [16, 11, 12, 6, 5, 4, "UT"],
    ),  # rum 16: ut genom egna dörren vid 11 när 18 larmar
    ({17, 18}, 16, [16, 11, 12, 6, 5, 4, "UT"]),
    (
        {3},
        18,
        [18, 13, 6, 5, 4, "UT"],
    ),  # rum 18 går ut genom sin dörr vid 13, inte genom väggen till 12
    ({12}, 18, [18, 13, 6, 5, 4, "UT"]),
    (
        {13},
        18,
        [18, 16, 11, 12, 6, 5, 4, "UT"],
    ),  # dörr 13 larmar: genom dörren till 16 och ut vid 11
    (
        {14, 9, 10, 11},
        15,
        [15, 17, 16, 18, 13, 6, 5, 4, "UT"],
    ),  # 17 och 16 står i samma rum
    ({14, 9, 10, 11}, 17, [17, 16, 18, 13, 6, 5, 4, "UT"]),
    ({11}, 17, [17, 15, 9, 7, 3, 2, 1, "UT"]),
    ({11, 13}, 18, [18, 16, 17, 15, 9, 7, 3, 2, 1, "UT"]),  # 18 ut mot nod 1 när dörr 11 och 13 larmar
    ({9, 11, 13}, 18, [18, 16, 17, 15, 14, 8, 7, 3, 2, 1, "UT"]),  # bara vägen via 14 och 8 är kvar
    ({9, 11, 14}, 15, [15, 17, 16, 18, 13, 6, 5, 4, "UT"]),  # bara dörr 13 är kvar
    ({12, 6}, 13, [13, 18, 16, 11, 10, 7, 3, 2, 1, "UT"]),  # dörr 13: hallen och trapphuset stängda, in i rummet
    ({3, 10}, 8, [8, 14, 15, 17, 11, 12, 6, 5, 4, "UT"]),  # dörr 8: avskuren från hallen, genom rummen
    ({10, 12}, 11, [11, 17, 15, 9, 7, 3, 2, 1, "UT"]),  # dörr 11: genom rummet till dörr 9
]
for alarms, start, want in SCENARIOS:
    got = routing.path_of(routing.compute(topo, alarms), start)
    check(got == want, f"larm {sorted(alarms)} nod {start}: väg {got}, väntade {want}")
    check(
        cpp(alarms)[start][1] == str(want[1]),
        f"larm {sorted(alarms)} nod {start}: C++ går till {cpp(alarms)[start][1]}, väntade {want[1]}",
    )

kind = {i: topo.nodes[i].get("kind") for i in ids}
check(
    all(kind[i] in ("stair", "hall", "door", "room") for i in ids),
    "alla noder ska ha kind",
)
check(
    not any(f == 18 and t == 12 for f, t, _, _ in topo.edges),
    "nod 18 får inte gå genom väggen till 12",
)
for a in ids:  # inget enskilt larm får lämna en annan nod utan väg ut
    none = [i for i, r in routing.compute(topo, {a}).items() if r["mode"] == "NONE"]
    check(not none, f"larm {a}: frågetecken på {none}")
through = [i for i in ids if kind[i] in ("stair", "hall")]
random.seed(5)
groups = (
    [{a} for a in ids]
    + [set(p) for p in itertools.combinations(ids, 2)]
    + [set(random.sample(ids, random.randint(3, 8))) for _ in range(300)]
)
n_paths = 0
for alarms in groups:
    res = routing.compute(topo, alarms)
    for i in through:
        path = routing.path_of(res, i)
        bad = [j for j in path[1:] if j != "UT" and kind[j] in ("door", "room")]
        check(
            not bad,
            f"larm {sorted(alarms)}: vägen från {kind[i]} {i} går via dörr/rum {bad}: {path}",
        )
        n_paths += 1
print(
    f"OK: {len(SCENARIOS)} scenarier, och {n_paths} vägar från hall och trapphus går aldrig via dörr eller rum"
)

# ---------------------------------------------------------------- 1c. vägen ut från en nod som larmar
for alarms, start, want in [
    ({3}, 3, [3, 7, 10, 12, 6, 5, 4, "UT"]),  # trapphuset stängt: via hallen
    ({7}, 7, [7, 3, 2, 1, "UT"]),
    ({3}, 1, [1, "UT"]),  # står vid utgången: ut där
    ({3}, 2, []),
]:  # plan 2 i stängt trapphus: ingen väg
    got = routing.escape(topo, alarms, start)[0]
    check(
        got == want,
        f"larm {sorted(alarms)}: vägen ut från nod {start} är {got}, väntade {want}",
    )
n_esc = 0
for alarms in groups:
    res = routing.compute(topo, alarms)
    closed = topo.closed(alarms)
    for i in closed:
        path, dm = routing.escape(topo, alarms, i, res)
        check(
            not [j for j in path[1:] if j in closed],
            f"larm {sorted(alarms)}: vägen ut från {i} går genom stängd nod: {path}",
        )
        if path and path[1] != "UT":  # lika lång som kanten + grannens väg ut
            e = next(d for f, t, d, _ in topo.edges if f == i and t == path[1])
            check(
                dm == e + res[path[1]]["dm"],
                f"larm {sorted(alarms)}: fel längd från {i}",
            )
        n_esc += 1
print(
    f"OK: vägen ut från noder som larmar ({n_esc} fall) går aldrig genom en stängd nod"
)


# ---------------------------------------------------------------- 1d. lampor per nodtyp (sim/lampview.py)
def views(alarms):
    res = routing.compute(topo, alarms)
    return res, {i: lampview.view(topo, res, i) for i in ids}


# kända fall
res, v = views({3})
check(
    v[3] is None and v[1] is None,
    "larm 3: trapphusnoderna i stängt trapphus har ingen lampa (kryss)",
)
check(
    v[6] == {"lamp": "green", "dir": "up"}
    and v[5] == {"lamp": "green", "dir": "up"}
    and v[4] == {"lamp": "green", "dir": "up"},
    f"larm 3: höger trapphus pil uppåt (ner för trappan och ut): {v[6]}, {v[5]}, {v[4]}",
)
check(
    v[7] == {"lamp": "green", "dir": "right"}
    and v[10] == {"lamp": "green", "dir": "right"}
    and v[12] == {"lamp": "green", "dir": "right"},
    f"larm 3: hallen pekar höger mot 6: {v[7]}, {v[10]}, {v[12]}",
)
check(v[8] == {"lamp": "green", "dir": "up"}, f"larm 3: dörr 8 grön pil ut: {v[8]}")
res, v = views({11})
check(
    v[7] == {"lamp": "green", "dir": "left"}
    and v[12] == {"lamp": "green", "dir": "right"},
    f"larm 11: 7 vänster, 12 höger: {v[7]}, {v[12]}",
)
check(
    v[17] == {"lamp": "green", "dir": "left"} and v[15] == {"lamp": "yellow", "dir": None},
    f"larm 11: 17 grön mot 15, 15 gul: {v[17]}, {v[15]}",
)
res, v = views({11, 13})
check(
    v[18] == {"lamp": "green", "dir": "left"}
    and v[17] == {"lamp": "green", "dir": "left"}
    and v[16]["lamp"] == "yellow"
    and v[15]["lamp"] == "yellow",
    f"larm 11 och 13: 18 och 17 gröna mot 16 och 15, 16 och 15 gula: {v[18]}, {v[17]}, {v[16]}, {v[15]}",
)
res, v = views({14, 9, 10, 11})
check(
    v[15] == {"lamp": "green", "dir": "right"}
    and v[17] == {"lamp": "yellow", "dir": None},
    f"larm 14, 9, 10, 11: 15 grön mot 17, 17 gul: {v[15]}, {v[17]}",
)
res, v = views({12})
check(
    v[16] == {"lamp": "green", "dir": "right"}
    and v[18] == {"lamp": "yellow", "dir": None},
    f"larm 12: 16 grön mot 18, 18 gul: {v[16]}, {v[18]}",
)
res, v = views({13})
check(
    v[18] == {"lamp": "green", "dir": "left"} and v[16] == {"lamp": "yellow", "dir": None},
    f"larm 13: 18 grön mot 16, 16 gul: {v[18]}, {v[16]}",
)
res, v = views({8, 9, 15})
check(v[14] is None and res[14]["mode"] == "NONE", "rum 14 utan säker väg är släckt")
res, v = views({10, 12})  # dörr 11 kommer inte ut till hallen: in i rummet och ut genom dörr 9
check(v[11] == {"lamp": "green", "dir": "down"}, f"larm 10 och 12: dörr 11 grön pil in i rummet: {v[11]}")
res, v = views({6, 7})  # våningen avskuren från båda trapphusen
check(v[11] == {"lamp": "yellow", "dir": None}, f"larm 6 och 7: dörr 11 gul: {v[11]}")
check(all(x is None for x in views(set())[1].values()), "inga larm: allt släckt")

# regler i alla larmscenarier
n_views = 0
for alarms in groups:
    res, v = views(alarms)
    for i in ids:
        x, k, r = v[i], kind[i], res[i]
        n_views += 1
        if r["mode"] == "X":
            check(
                x is None,
                f"larm {sorted(alarms)}: nod {i} larmar och ska ritas som kryss, inte {x}",
            )
            continue
        if x is None:
            check(
                r["mode"] == "NONE"
                and k not in ("door",)
                and lampview.partner(topo, i) is None,
                f"larm {sorted(alarms)}: nod {i} ({k}) släckt fast läge {r['mode']}",
            )
            continue
        check(x["lamp"] in ("green", "yellow"), f"nod {i}: okänd lampa {x}")
        if x["lamp"] == "green":
            check(
                r["mode"] in ("LEFT", "RIGHT"),
                f"larm {sorted(alarms)}: nod {i} grön utan väg ut",
            )
        if lampview.partner(topo, i) is not None:
            p = lampview.partner(topo, i)
            check(
                (x["lamp"] == "green") == (r["next"] == p),
                f"larm {sorted(alarms)}: nod {i} grön om och bara om vägen går via {p}: {x}, {r}",
            )
            if x["lamp"] == "green":
                check(
                    x["dir"]
                    == ("right" if topo.nodes[p]["x"] > topo.nodes[i]["x"] else "left"),
                    f"nod {i}: pilen ska peka mot {p}",
                )
                check(
                    v[p] is None or v[p]["lamp"] != "green",
                    f"larm {sorted(alarms)}: grönt åt båda hållen vid {i}/{p}",
                )
        elif k == "stair":
            check(
                x["lamp"] == "green" and x["dir"] in ("up", "down"),
                f"larm {sorted(alarms)}: trapphus {i} bara upp/ner: {x}",
            )
            if (
                r["next"] == "UT"
                or topo.nodes[r["next"]]["floor"] < topo.nodes[i]["floor"]
            ):
                check(
                    x["dir"] == "up",
                    f"larm {sorted(alarms)}: trapphus {i} ner för trappan ska vara pil uppåt",
                )
        elif k == "hall":
            check(
                x["lamp"] == "green" and x["dir"] in ("left", "right"),
                f"larm {sorted(alarms)}: hall {i} bara vänster/höger: {x}",
            )
            nx = topo.nodes[r["next"]]
            check(
                x["dir"] == ("right" if nx["x"] > topo.nodes[i]["x"] else "left"),
                f"larm {sorted(alarms)}: hall {i} pekar inte mot {r['next']}",
            )
            check(
                r["next"] not in alarms,
                f"larm {sorted(alarms)}: hall {i} pekar mot faran",
            )
        elif k == "door":
            into_room = r["mode"] in ("LEFT", "RIGHT") and kind[r["next"]] == "room"
            check(
                x == {"lamp": "green", "dir": "down" if into_room else "up"}
                or (x == {"lamp": "yellow", "dir": None} and r["mode"] == "NONE"),
                f"larm {sorted(alarms)}: dörr {i} ska visa grön pil ut (upp), in i rummet (ner) eller gul: {x}",
            )
        else:
            check(
                x["lamp"] == "green" and x["dir"] in ("up", "down", "left", "right"),
                f"larm {sorted(alarms)}: rum {i}: {x}",
            )
print(
    f"OK: lampor per nodtyp i {n_views} fall (trapphus upp/ner, hall vänster/höger, dörr grön/gul, aldrig grönt åt båda hållen)"
)

# ---------------------------------------------------------------- 1d2. kortets lampregel (src/lamp_rule.cpp) == simulatorns
subprocess.check_call(
    ["g++", "-std=c++11", "-Wall", "-Wextra", "-I" + ROOT + "/include", "-I" + ROOT + "/src",
     ROOT + "/host_test/lamp_dump.cpp", ROOT + "/src/route.cpp", ROOT + "/src/lamp_rule.cpp", "-o", "/tmp/sim_lamp_dump"]
)
n_lamp = 0
for alarms in groups:
    out = subprocess.run(["/tmp/sim_lamp_dump"] + [str(a) for a in sorted(alarms)], capture_output=True, text=True, check=True).stdout
    got = dict((int(i), sig) for i, sig in (line.split() for line in out.splitlines() if line))
    res = routing.compute(topo, alarms)
    for i in ids:
        want = lampview.board_signal(topo, res, i)
        check(got[i] == want, f"larm {sorted(alarms)}: kortet på nod {i} tänder {got[i]}, simulatorn visar {want}")
        n_lamp += 1
print(f"OK: kortets lampregel (C++) == simulatorns lampa (grön/gul/släckt/larm) i {n_lamp} fall")

# ---------------------------------------------------------------- 1e. rummen 15-18 är bara instängda när alla vägar ut är blockerade
# Vägarna ut ur rummen: dörr 9 (från 15), 14 och vidare dörr 8, dörr 11 (från 16 och 17) och dörr 13 (från 18).
# Dörrarna leder bara till hallen, så om en dörr har en egen väg ut går den att använda.
ROOMS = (15, 16, 17, 18)
n_rooms = 0
for k in range(1, 6):
    for S in itertools.combinations([i for i in ids if i not in ROOMS], k):
        S = set(S)
        res = routing.compute(topo, S)
        closed = topo.closed(S)
        ok = lambda n: n not in closed and res[n]["mode"] in ("LEFT", "RIGHT")
        exits = {"9": ok(9), "11": ok(11), "13": ok(13), "14->8": 14 not in closed and ok(8)}
        for r in ROOMS:
            has = res[r]["mode"] in ("LEFT", "RIGHT")
            check(has == any(exits.values()), f"larm {sorted(S)}: rum {r} väg ut={has}, men vägarna ut är {exits}")
            n_rooms += 1
print(f"OK: rummen 15-18 är bara instängda när alla vägar ut (9, 14->8, 11, 13) är blockerade ({n_rooms} fall)")

n_doors = 0
for a_, b_ in itertools.combinations(ids, 2):
    S = {a_, b_}
    res = routing.compute(topo, S)
    closed = topo.closed(S)
    cut = (closed & {1, 2, 3} and closed & {4, 5, 6}) or (closed & {4, 5, 6} and 7 in closed)
    for d in (8, 9, 11, 13):
        if d in closed:
            continue
        n_doors += 1
        check((res[d]["mode"] == "NONE") == bool(cut), f"larm {sorted(S)}: dörr {d} instängd={res[d]['mode'] == 'NONE'}, avskuren={bool(cut)}")
print(f"OK: dörrarna är bara instängda när våningen är avskuren från båda trapphusen ({n_doors} fall)")

# ---------------------------------------------------------------- 2. hela kedjan
host = subprocess.run(
    [ROOT + "/host_test/build_node_host.sh"], capture_output=True, text=True, check=True
).stdout.strip()
REAL = 3
hub = server.build([], [f"{host} {REAL}"])
srv = server.start(hub, "127.0.0.1", 0)
PORT = srv.server_address[1]


def api(method, path, body=None):
    c = http.client.HTTPConnection("127.0.0.1", PORT, timeout=5)
    c.request(
        method,
        path,
        body=json.dumps(body) if body is not None else None,
        headers={"Content-Type": "application/json"},
    )
    r = c.getresponse()
    data = r.read()
    c.close()
    try:
        return r.status, json.loads(data)
    except ValueError:
        return r.status, data.decode()


def state():
    return api("GET", "/api/state")[1]


def wait(pred, what, timeout=4.0):
    t0 = time.time()
    while time.time() - t0 < timeout:
        s = state()
        if pred(s):
            return s
        time.sleep(0.05)
    check(
        False,
        "timeout: "
        + what
        + "\n"
        + json.dumps(state()["boards"])
        + json.dumps(state()["alarms"]),
    )


def node(s, i):
    return next(n for n in s["nodes"] if n["id"] == i)


def expected_signal(alarms):
    return lampview.board_signal(topo, routing.compute(topo, set(alarms)), REAL)


def board_matches(alarms, what):
    want = expected_signal(alarms)
    s = wait(
        lambda s: s["boards"][0]["signal"] == want, f"{what}: kortet ska visa {want}"
    )
    return s


s = wait(
    lambda s: s["boards"] and s["boards"][0]["node_id"] == REAL,
    "kortet presenterar sig",
)
check(node(s, REAL)["real"], "nod 3 ska vara ett riktigt kort")
check(s["alarms"] == [], "inga larm från start")

# a) klick på virtuell nod 9
api("POST", "/api/click", {"id": 9})
s = wait(lambda s: s["alarms"] == [9], "larm nod 9")
board_matches({9}, "larm 9")
check(node(s, REAL)["mode"] == "RIGHT", "nod 3 ska peka ner för trappan vid larm 9")

# b) knapptryck på riktiga kortet (klick på dess nod) -> larm från kortet
api("POST", "/api/click", {"id": REAL})
s = wait(lambda s: s["alarms"] == [3, 9], "kortets egna larm syns i simuleringen")
check(node(s, REAL)["mode"] == "X", "nod 3 ska visa X")
board_matches({3, 9}, "eget larm")
check(
    any("knapp på kortet" in e["text"] for e in s["events"]),
    "händelsen 'knapp på kortet' ska loggas",
)

# c) tryck igen: X blinkar, sedan släcks kortets larm
api("POST", "/api/click", {"id": REAL})
s = wait(lambda s: s["alarms"] == [9], "avstängning av kortets larm", timeout=4)
board_matches({9}, "efter avstängning")

# d) slå av nod 9, allt släckt
api("POST", "/api/click", {"id": 9})
wait(lambda s: s["alarms"] == [], "alla larm borta")
board_matches(set(), "inga larm")

# e) slumpade klick på virtuella noder: kortet ska alltid visa samma som simuleringen
random.seed(11)
active = set()
for step in range(40):
    nid = random.choice([i for i in ids if i != REAL])
    api("POST", "/api/click", {"id": nid})
    active ^= {nid}
    wait(
        lambda s: sorted(s["alarms"]) == sorted(active),
        f"steg {step}: larmmängd {sorted(active)}",
    )
    board_matches(active, f"steg {step} larm {sorted(active)}")
n_fuzz = 40

# f) efter pausen ska simulatorn säga att kortet stämmer
time.sleep(server.MATCH_GRACE_S + 0.3)
s = state()
check(
    node(s, REAL)["match"] is True,
    "kortet ska markeras som 'stämmer' när allt är lugnt",
)

# g) rensa alla
api("POST", "/api/clear")
wait(lambda s: s["alarms"] == [], "rensa")
board_matches(set(), "efter rensa")

# g2) nod med riktigt kort dras bort: kortet visar gult, knappen gör inget; tillbaka: släckt igen
check(api("POST", "/api/remove", {"id": REAL})[0] == 200, "en nod med riktigt kort går att dra bort")
wait(lambda s: s["boards"][0]["signal"] == "YELLOW", "borttagen nod: kortet ska visa gult")
api("POST", "/api/click", {"id": 9})
wait(lambda s: s["alarms"] == [9], "larm 9 medan kortets nod är borttagen")
time.sleep(0.3)
check(state()["boards"][0]["signal"] == "YELLOW", "kortet visar gult även när det larmar någon annanstans")
api("POST", "/api/restore", {"id": REAL})
board_matches({9}, "kortets nod tillbaka: samma lampa som simuleringen")
api("POST", "/api/clear")
wait(lambda s: s["alarms"] == [], "rensa efter borttagning")
board_matches(set(), "efter rensa (kortet tillbaka)")

# h) SSE-ström
c = http.client.HTTPConnection("127.0.0.1", PORT, timeout=5)
c.request("GET", "/api/stream")
r = c.getresponse()
check(
    r.status == 200 and "text/event-stream" in r.getheader("Content-Type"), "SSE-rubrik"
)
line = r.fp.readline().decode()
check(
    line.startswith("data: ") and len(json.loads(line[6:])["nodes"]) == len(ids),
    "SSE skickar status direkt",
)
c.close()

# i) felaktiga anrop
check(
    api("POST", "/api/click", {"id": "x"})[0] == 400, "id som inte är heltal ska ge 400"
)
check(
    api("POST", "/api/click", {"id": 99})[0] == 200 and state()["alarms"] == [],
    "okänd nod ignoreras",
)
check(api("GET", "/finns-inte")[0] == 404, "okänd sökväg ska ge 404")
st = http.client.HTTPConnection("127.0.0.1", PORT, timeout=5)
st.request("GET", "/")
r = st.getresponse()
body = r.read().decode()
check(r.status == 200 and "resQ-simulator" in body, "startsidan ska levereras")
st.request("GET", "/karta.png")
r = st.getresponse()
png = r.read()
check(r.status == 200 and png[:4] == b"\x89PNG", "kartbilden ska levereras")
st.request("GET", "/lamps.json")
r = st.getresponse()
lj = r.read()
check(r.status == 200, "lamps.json ska levereras")
LJ = json.loads(lj)
topo_ids = [
    n["id"]
    for n in json.load(
        open(
            os.path.join(
                os.path.dirname(os.path.abspath(__file__)), "..", "topology.json"
            )
        )
    )["nodes"]
]
check(
    sorted(int(k) for k in LJ["nodes"]) == sorted(topo_ids), "lamps.json har alla noder"
)
check(
    all(
        len(v["triangles"]) == 2 and sorted(v["lamp_map"].values()) == [0, 1]
        for v in LJ["nodes"].values()
    ),
    "varje nod har 2 trianglar med olika lampor",
)
check(all(v["cross"] for v in LJ["nodes"].values()), "varje nod har ett kryss")

check(
    sorted(map(tuple, state()["links"])) == [(1, 2), (2, 3), (4, 5), (5, 6)],
    "trapphusen förbinder våningarna (links)",
)

# i2) dra bort och sätt tillbaka noder
api("POST", "/api/clear", {})
api("POST", "/api/click", {"id": 9})
s9 = node(state(), 9)
check(
    s9["mode"] == "X" and s9["path"] == [9, 7, 3, 2, 1, "UT"] and s9["meters"] == 54.9,
    f"nod 9 som larmar ska visa vägen ut härifrån: {s9}",
)
check(
    s9["view"] is None
    and node(state(), 10)["view"] == {"lamp": "green", "dir": "left"}
    and node(state(), 15)["pair"],
    "servern skickar lampvyn (view) och pair",
)
before = {n["id"]: (n["mode"], n["next"]) for n in state()["nodes"] if n["id"] != 9}
check(api("POST", "/api/remove", {"id": 9})[0] == 200, "remove svarar 200")
s9 = [n for n in state()["nodes"] if n["id"] == 9][0]
check(
    s9["removed"] and s9["mode"] == "OFF" and state()["alarms"] == [],
    "borttagen nod släcks och dess larm försvinner",
)
api("POST", "/api/click", {"id": 9})
check(state()["alarms"] == [], "borttagen nod kan inte larma")
# borttagen nod spärrar vägen (som vid fara) men larmar inte
api("POST", "/api/restore", {"id": 9})
api("POST", "/api/click", {"id": 2})  # vänster trapphus stängt (nod 3 är kortet i testet): 8 går 8 -> 10 -> 12 -> 6
check(node(state(), 8)["path"] == [8, 10, 12, 6, 5, 4, "UT"], f"larm 2: 8 via 10: {node(state(), 8)['path']}")
api("POST", "/api/remove", {"id": 10})
s = state()
check(s["alarms"] == [2] and node(s, 10)["removed"] and node(s, 10)["mode"] == "OFF",
      "borttagen nod 10 larmar inte och är släckt")
check(node(s, 8)["path"] == [8, 14, 15, 17, 11, 12, 6, 5, 4, "UT"],
      f"larm 2, 10 borttagen: 8 går runt platsen genom rummen: {node(s, 8)['path']}")
check(node(s, 7)["mode"] == "NONE", f"larm 2, 10 borttagen: hallen vid 7 har ingen väg: {node(s, 7)}")
check(not any(10 in n["path"] for n in s["nodes"]), "ingen väg går genom den borttagna noden")
api("POST", "/api/restore", {"id": 10})
check(node(state(), 8)["path"] == [8, 10, 12, 6, 5, 4, "UT"], "när 10 sätts tillbaka går 8 via 10 igen")
api("POST", "/api/clear", {})
api("POST", "/api/remove", {"id": 10})
check(all(n["mode"] == "OFF" for n in state()["nodes"]), "utan larm påverkar en borttagen nod ingenting")
api("POST", "/api/restore", {"id": 10})
api("POST", "/api/remove", {"id": 9})
check(api("POST", "/api/remove", {"id": "x"})[0] == 400, "remove med fel id ger 400")
api("POST", "/api/restore", {"id": 9})
check(
    not [n for n in state()["nodes"] if n["id"] == 9][0]["removed"], "nod satt tillbaka"
)
api("POST", "/api/click", {"id": 9})
check(state()["alarms"] == [9], "återsatt nod kan larma igen")
api("POST", "/api/clear", {})

# j) larm går ut efter tiden (utan kort)
server.ALARM_S = 0.2
h2 = server.build([], [])
threading_started = server.threading.Thread(target=h2.expire_loop, daemon=True)
threading_started.start()
h2.click(5)
check(h2.alarms.keys() == {5}, "larm 5 skapat")
t0 = time.time()
while h2.alarms and time.time() - t0 < 8:
    time.sleep(0.2)
check(not h2.alarms, "larmet ska gå ut av sig självt")

print(
    f"OK: hela kedjan (server + nodlogik): {checks} kontroller, {n_fuzz} slumpade klick, kortet stämde med simuleringen hela tiden"
)
