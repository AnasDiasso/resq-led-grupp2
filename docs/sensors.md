# Sensors

Both sensors are optional and work independently of the alarm and routing system. Wiring is in the [README](../README.md#wiring).

## mmWave presence detection

An HMMD 24 GHz mmWave radar detects whether someone is moving near the node. Code: [src/mmwave_presence.cpp](../src/mmwave_presence.cpp).

- The sensor reports signal energy in 16 zones of 70 cm each, up to 11.2 m. The first zone (0–70 cm) is always noisy and is skipped.
- For the first 3 seconds after start, the node learns the normal noise level in each zone. Keep the area in front of the sensor empty if possible.
- Movement is detected when the energy in a zone rises clearly above its normal level. Presence is held for 5 seconds after the last movement.
- The normal level keeps adapting, so a permanent change (for example a fan) stops counting as presence after a few minutes.

The node prints `NARVARO` / `INGEN NARVARO` on Serial when the status changes. Sensitivity and range are set at the top of `mmwave_presence.cpp` (`SENSITIVITY_FACTOR`, `SENSITIVITY_MARGIN`, `MAX_DISTANCE_CM`, `HOLD_MS`).

The presence status is not yet used by the alarm or the LEDs.

## People counter (in development)

The counting logic is implemented in [src/people_counter.cpp](../src/people_counter.cpp), but it is not yet connected to any pins or called from `main.cpp`.

Two laser beams across a doorway count people going in and out. Mount beam 1 on the outside and beam 2 on the inside, so that a person blocks them one after the other.

| Order the beams are blocked | Counted as |
| --------------------------- | ---------- |
| Beam 1, then beam 2         | One person in  |
| Beam 2, then beam 1         | One person out |

- A crossing must be finished within 3 seconds, otherwise it is discarded.
- A person who turns back is not counted. Unclear patterns are discarded.
- The occupancy never goes below zero.

```cpp
PeopleCounter counter;                                  // optional timeout in ms, default 3000
counter.update(beam1Blocked, beam2Blocked, millis());   // call often, e.g. in loop()
counter.getTotalEntered();
counter.getTotalExited();
counter.getCurrentOccupancy();
counter.reset();
```
