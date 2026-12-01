#pragma once
#include <stdint.h>
#include "led_guidance.h"
#include "route.h"

// Vilken lysdiod kortet tänder: röd = larm, grön = ta den här vägen, gul = ta inte den här vägen.
// Samma regel som simulatorn (sim/lampview.py, board_signal). Inga Arduino-beroenden, så koden testas på datorn.
//
//   larmar (eller ligger i en larmande zon)        röd (CROSS)
//   trapphus (1-6)    pil uppåt (ner för trappan, eller ut)   grön,   pil nedåt (upp en våning)   gul
//   hall (7, 10, 12)  pil åt höger                            grön,   pil åt vänster              gul
//   parnod (15/17, 16/18): vägen går via partnern             grön,   annars                      gul
//   dörr (8, 9, 11, 13): har en väg ut                        grön,   annars                      gul
//   rum (14): har en väg ut                                   grön
//   ingen säker väg (trapphus, hall, rum 14)                  släckt
//   noden saknas (borttagen i simulatorn, kommandot u)        gul (sköts i NodeController)
enum class NodeKind : uint8_t { STAIR = 0, HALL = 1, DOOR = 2, ROOM = 3 };   // samma nummer som scripts/gen_topology.py

LedSignal lampFor(uint8_t selfIdx, const RouteResult &r);
