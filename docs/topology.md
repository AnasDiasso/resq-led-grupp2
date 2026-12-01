# Building topology

The building is defined in [topology.json](../topology.json): 18 nodes, distances in meters (estimated from the map, pixel distance × 0.05 m). The build turns it into `include/topology.h`, so edit the JSON, never the header, and flash every board again after a change.

## Exits and stairwells

Exits are at nodes **1** and **4** (ground-floor entrances). Stairwells:

```text
3 → 2 → 1
6 → 5 → 4
```

An alarm closes every node in the same `zone`, so an alarm in a stairwell closes the whole stairwell.

## Floor 3: hall, doors and rooms

Every node has a `kind`: `stair` (1–6), `hall`, `door` or `room`.

1. **Hall (7, 10, 12)** is the way out, in both directions between the stairwells:

   ```text
   3 ↔ 7 ↔ 10 ↔ 12 ↔ 6
   ```

2. **Doors (8, 9, 11, 13)** are never a way through. They only have edges *towards* the hall (door 13 also straight to 6), so a route from the hall or a stairwell never enters a door or room. Someone at a door can go back into the room behind it and out through another door when the hall next to it is closed. A door is only without a route when the whole floor is cut off from both stairwells.

   ```text
   8 → 7, 10 (14)    9 → 7, 10 (15)    11 → 10, 12 (17)    13 → 6, 12 (18)
   ```

3. **Rooms (14–18)** only lead out through their doors:

   ```text
   14 → 8    14 ↔ 15    15 → 9    15 ↔ 17    17 → 11, 16    16 → 11, 17    16 ↔ 18 → 13
   ```

   - Room 14 can go through room 15, so it still has a way out when doors 8 and 9 both alarm.
   - 16 and 17 share a room that opens at door 11. 18 goes out through door 13.
   - Rooms 15–18 have four ways out (door 9, node 14 + door 8, door 11, door 13). They are only without a route when all four are blocked. `sim/test_sim.py` checks all combinations of up to five alarms.
   - Nodes 15, 16 and 17 have three neighbours but two arrows, so two neighbours share an arrow. `gen_topology.py` warns about this; it is intentional.

Examples:

| Alarm    | Node | Route out                          |
| -------- | ---- | ---------------------------------- |
| 3        | 7    | 7 → 10 → 12 → 6 → 5 → 4            |
| 7        | 8    | 8 → 10 → 12 → 6 → 5 → 4            |
| 8 and 9  | 14   | 14 → 15 → 17 → 11 → 12 → 6 → 5 → 4 |
| 12       | 13   | 13 → 6 → 5 → 4                     |
| 7 and 18 | 16   | 16 → 11 → 12 → 6 → 5 → 4           |

## Lamps per node type

Three LEDs: **red = alarm**, **green = take this way**, **yellow = do not take this way**. Same rule on the boards (`src/lamp_rule.cpp`) and in the simulator (`sim/lampview.py`).

| Node type | Green (GPIO23) | Yellow (GPIO22) | Off |
| --------- | -------------- | --------------- | --- |
| Stairwell (1–6) | Down the stairs, or out | Up one floor | No safe route |
| Hall (7, 10, 12) | Simulator arrow right | Simulator arrow left | No safe route |
| Door (8, 9, 11, 13) | There is a route out | No route at all | – |
| Pairs 15/17, 16/18 | Route goes through the door to the partner | Otherwise | – |
| Room 14 | There is a route out | – | No safe route |
| Removed in the simulator | – | Always | – |

Red (GPIO2) always means alarm. [lampor_per_nod.md](lampor_per_nod.md) lists which arrow points where on every node.

## Lamp extraction from the map

Lamp positions come from orange triangles in [karta.png](karta.png). On each node the leftmost triangle is LEFT/green, the other RIGHT/yellow; for each path the triangle pointing most closely along it is chosen.

```bash
pip install numpy scipy Pillow
python3 tools/extract_lamps.py      # writes sim/lamps.json, topology.json lamps, lampor_per_nod.md
```

> [!WARNING]
> Nodes 15–18 are set by hand. `extract_lamps.py` overwrites them in `sim/lamps.json` and `topology.json`. Back up both files first.

The simulator uses a map without triangles ([karta_ren.png](karta_ren.png)). Regenerate it after replacing the map:

```bash
pip install opencv-python numpy scipy
python3 tools/make_clean_map.py
```
