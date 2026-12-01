"""
Hur simulatorn visar lamporna på en nod, beroende på nodens typ (kind i topology.json).
Bara visualisering: korten använder fortfarande LEFT/RIGHT från route.cpp.

view(topo, res, nid) -> None (släckt) eller {"lamp": "green" | "yellow", "dir": "up" | "down" | "left" | "right" | None}
  res är resultatet från routing.compute. Noder som larmar (läge X) ritas med rött kryss av webbsidan och får None här.

  stair  (1-6)        en grön pil, bara upp eller ner. Uppåt = ner för trappan (eller ut genom utgången),
                      nedåt = upp en våning. Till hallen på samma plan: lodrätt mot nästa nod på kartan.
  hall   (7, 10, 12)  en grön pil, vänster eller höger mot nästa nod på snabbaste vägen.
  door   (8, 9, 11, 13) grön pil ut mot hallen (uppåt), eller in i rummet (nedåt) när hallen är stängd och
                      vägen går ut genom en annan dörr. Gul lampa om ingen säker väg finns.
  par    (partner i topology.json: 15/17, 16/18) grön pil mot partnern om vägen går via partnern, annars gul lampa.
  room   (14)         grön pil i den riktning (upp, ner, vänster, höger) som ligger närmast nästa nod.
"""



def partner(topo, nid):
    """Noden på andra sidan dörren (fältet partner i topology.json), eller None."""
    return topo.nodes[nid].get("partner")


def _kind(topo, nid):
    return topo.nodes[nid].get("kind", "room")


def _toward(topo, nid, other, axis=None):
    """Riktningen från nid mot other på kartan. axis: 'x' (vänster/höger), 'y' (upp/ner) eller None (närmast)."""
    a, b = topo.nodes[nid], topo.nodes[other]
    dx, dy = b["x"] - a["x"], b["y"] - a["y"]
    if axis == "x" or (axis is None and abs(dx) >= abs(dy)):
        return "right" if dx > 0 else "left"
    return "down" if dy > 0 else "up"


def view(topo, res, nid):
    r = res[nid]
    mode, nxt = r["mode"], r["next"]
    if mode in ("OFF", "X"):
        return None
    kind = _kind(topo, nid)

    p = partner(topo, nid)
    if p is not None:  # paren vid dörrarna: aldrig grönt åt båda hållen
        if mode in ("LEFT", "RIGHT") and nxt == p:
            return {"lamp": "green", "dir": _toward(topo, nid, nxt, "x")}
        return {"lamp": "yellow", "dir": None}

    if kind == "door":
        if mode in ("LEFT", "RIGHT"):
            if _kind(topo, nxt) == "room":  # hallen är stängd: tillbaka in i rummet och ut genom en annan dörr
                return {"lamp": "green", "dir": "down"}
            return {"lamp": "green", "dir": "up"}
        return {"lamp": "yellow", "dir": None}  # ingen säker väg alls

    if mode not in ("LEFT", "RIGHT"):  # ingen säker väg: släckt
        return None

    if kind == "stair":
        if nxt == "UT":
            return {"lamp": "green", "dir": "up"}
        f0, f1 = topo.nodes[nid]["floor"], topo.nodes[nxt]["floor"]
        if f1 < f0:
            return {"lamp": "green", "dir": "up"}  # ner för trappan
        if f1 > f0:
            return {"lamp": "green", "dir": "down"}  # upp en våning
        return {"lamp": "green", "dir": _toward(topo, nid, nxt, "y")}

    if kind == "hall":
        return {"lamp": "green", "dir": _toward(topo, nid, nxt, "x")}

    # rum (14): närmaste riktning mot nästa nod (förslag, designen för 14 är öppen)
    return {"lamp": "green", "dir": _toward(topo, nid, nxt)}


def board_signal(topo, res, nid):
    """Vad ett riktigt kort tänder (src/lamp_rule.cpp): 'X' (larm, röd), 'GREEN', 'YELLOW' eller 'OFF'.
    Röd = larm, grön = ta den här vägen, gul = ta inte den här vägen. Trapphus: upp = grön, ner = gul.
    Hall: höger = grön, vänster = gul. En borttagen nod med kort visar gult (sköts av servern)."""
    if res[nid]["mode"] == "X":
        return "X"
    v = view(topo, res, nid)
    if v is None:
        return "OFF"
    if v["lamp"] == "yellow":
        return "YELLOW"
    if _kind(topo, nid) in ("stair", "hall") and partner(topo, nid) is None:
        return "GREEN" if v["dir"] in ("up", "right") else "YELLOW"
    return "GREEN"
