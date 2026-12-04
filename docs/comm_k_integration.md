# resQ ovanpå Grupp K:s kommunikationsbibliotek (comm 0.7.0, API 0.3)

## Översikt

```
  sim/server.py ──USB── bryggnod (K-ID 32) ─┐
     (virtuella noder,      src/bridge/      │  Grupp K:s radionät (ESP-NOW, kanal 1)
      signerar och                           ├── nod 1 (K-ID 5)   NodeController + CommRadio
      kontrollerar HMAC)                     ├── nod 2 (K-ID 6)
                                             ├── ...
                                             └── nod 18 (K-ID 22)
                            K:s kort: K-ID 1, 2, 3 och 4 (gateway mot servern)
```

- **Noden** (`pio run -e esp32dev`): `NodeController`, `route.cpp`, `protocol.cpp` och lamplogiken är oförändrade. Bara radion bakom `IRadio` är utbytt: `EspNowRadio` → `CommRadio` (`src/radio_comm.*`).
- **Larmpaketet** är samma signerade `AlarmPacket` (14 byte, HMAC-SHA256) som förut. Det ligger i datafältet i K:s meddelande med typen `RESQ_MSG_ALARM` (16) och skickas som broadcast. K:s bibliotek signerar inget, så HMAC och dubblettkontroll görs ovanpå.
- **Avsändaren** tas ur det signerade paketet, inte ur K:s `src_id`. Därför kan bryggan skicka för alla virtuella noder.
- **Bryggan** (`pio run -e bridge`) skickar vidare utan att titta i paketen. Simulatorn signerar och kontrollerar.
- **Uppkopplade kort**: varje nod skickar "jag lever" (`RESQ_MSG_HELLO`, typ 17, 1 byte = nodnumret) som broadcast varannan sekund. Bryggan skriver `HELLO <K-ID>`, och simulatorn ritar en grön ring runt noder som hörts de senaste 7 sekunderna och en grå streckad ring runt noder som tystnat. K:s `LINK` räcker inte, eftersom K:s statuscallback inte anropas när en nod hörs första gången.
- **Tappade noder är osäker väg**: en nod som har hörts men sedan tystnar i 7 s (eller som K:s keep-alive rapporterar som borta) räknas som tappad. Varje nod (`CommRadio::pollPeer` → `NodeController`, `EVT PEER_LOST`/`PEER_BACK`) och simulatorn räknar då vägen ut utan den: den går inte att passera, men den larmar inte och stänger ingen zon (`computeRoute(…, lostMask)`, samma som en borttagen nod i simulatorn). En nod som aldrig hörts påverkar ingenting. Korten kan se olika saker, eftersom var och en bara hör de noder som når den direkt via radio.

## Två nummer per kort

| | Nod | K-ID |
|---|---|---|
| Vad | rummets nummer i `topology.json` | kortets adress i K:s nät (`comm_init`) |
| Våra noder | 1–18 | nod + 4 = 5–22 |
| Bryggan | – | 32 |
| K:s kort | – | 1, 2, 3 och 4 (4 = gateway) |
| Används av | NodeController, lampor, simulatorn, larmpaketet | bara K:s bibliotek |

Omräkningen finns på ett ställe: `src/comm_ids.h` (och `BridgeBoard.COMM_ID_OFFSET` i simulatorn). `EVT LINK` och bryggans `LINK`/`RX` anger K-ID.

## Vad K levererade och varför vi ersätter en modul

K:s leverans (`comm/`) innehåller `comm_api.h` och en **förkompilerad** `libcomm.a`, men ingen källkod. Ur `libcomm.a` (med `objdump`) framgår att:

1. MAC-tabellen `NOD_MAC` har exakt 4 poster (K:s kort), och `comm_nodes_count()` returnerar alltid 4.
2. `comm_update()` slänger **varje** mottaget paket, även broadcast och keep-alive, om avsändarens MAC inte finns i tabellen.
3. Biblioteket är byggt med GCC 14.2 för ESP32 Arduino-kärnan **3.3.7** (ESP-IDF 5.5). ESP-NOW-callbacken läser `esp_now_recv_info_t`, som bara finns i IDF 5.

Utan ändring kan våra kort alltså skicka, men inget kort tar emot. Tills K levererar en version med våra MAC-adresser (ärendet: [arende_grupp_k.md](arende_grupp_k.md)) gör vi så här:

- `src/comm_resq/comm_nodes_resq.c` definierar samma fem symboler som K:s `comm_nodes.c.o`: `COMM_BROADCAST_MAC`, `comm_nodes_count`, `comm_nodes_mac_for_id`, `comm_nodes_id_for_mac` och `comm_nodes_id_for_own_mac`. Länkaren tar då aldrig med K:s modul ur arkivet. Det är kontrollerat i länkkartan: modulerna core, keepalive, reliable, routing och wifi kommer från `libcomm.a`, men inte nodes.
- **Inga av K:s filer är ändrade.** `comm/` är byte för byte som levererat, och `comm_api.h` är orörd.
- K:s fyra MAC står kvar oförändrade på K-ID 1–4. Datortest HT-COM-02 jämför dem byte för byte.
- Våra MAC-adresser fylls i `src/comm_resq/nodes_mac.h`. Fel K-ID och dubbletter stoppas vid kompilering (HT-COM-16).

Byter K version av `libcomm.a` måste vi kontrollera att `comm_nodes` fortfarande har samma fem symboler. Lägger K till en sjätte symbol i modulen blir det ett länkfel om dubbla definitioner, alltså inget tyst fel. Det bästa är att K tar in tabellen själva, och då tas `comm_nodes_resq.c` bort.

## Vad K:s bibliotek gör och inte gör för våra kort

Utläst ur `libcomm.a` 0.7.0:

| | Våra kort (K-ID 5–32) |
|---|---|
| Broadcast (larmen) | Skickas en gång, direkt. **Ingen ACK, och den skickas inte vidare av andra noder.** |
| Enskild sändning med ACK | Bara direkt till mottagaren: K:s routingtabell (`RUTT`) gäller bara kedjan 1–4. |
| Flera hopp | **Nej** för K-ID ≥ 5. |
| Keep-alive | Ja, för alla K-ID 1–32 (broadcast cirka var 2:a sekund, tappad efter cirka 6–7 s). |
| Kanal | Alltid 1 (`comm_wifi_start(1)`). `ESPNOW_CHANNEL` i `.env` används inte längre. |
| Peers | `comm_init` lägger till en ESP-NOW-peer per K-ID med MAC. ESP-NOW tillåter högst 20, och med 22 MAC och broadcast blir det 23, så de högsta K-ID:na får ingen peer. **Det påverkar bara enskild sändning, inte broadcast** (som larmen använder). |
| Gateway | HTTP-delen finns inte i `libcomm.a`. Ingen av våra noder eller bryggan blir gateway. K:s kort 4 är gateway. |

Därför gäller:

- **Larmen räcker ett radiohopp, precis som med vår gamla ESP-NOW-radio.** `CommRadio` skickar varje larm i tre kopior med 15 ms mellanrum. NodeController upprepar ett aktivt larm var 10:e sekund (`REANNOUNCE_MS`) och avstängningen en gång efter 2 s. Det är oförändrat.
- **Mål 1 "routing över flera hopp" går inte att uppfylla med K:s 0.7.0.** K:s egen "dynamisk omrouting" är planerad till M4.

## Förslag (inte genomförda, beslut behövs)

1. **Vidaresändning i CommRadio (flooding med dubblettkontroll).** När CommRadio godkänner ett nytt larmpaket skickar den samma 14 byte vidare en gång. Paketet är oförändrat, så signaturen gäller och dubblettkontrollen stoppar ekon. Det ger flera hopp utan att röra NodeController. Risken är att historiken i `AlarmCodec` bara rymmer 32 paket (det kända felet HT-PRO-06). Med 18 noder som var och en skickar vidare 3 kopior kan ett gammalt paket falla ur historiken och skickas vidare igen. Det bör lösas först, till exempel genom att bara skicka vidare om avsändaren inte redan larmar.
2. **Enskild sändning med ACK till grannar.** Möjligt för grannar inom räckhåll och med en peer (se peer-gränsen ovan). Det ger leveransbesked via `comm_get_stats`, men ingenting når längre än broadcast. Rekommendation: vänta, och prioritera förslag 1 eller K:s omrouting.

## Testat och inte testat

Se [testfall_comm.md](testfall_comm.md). Kort sammanfattat:

- **Testat på datorn:** CommRadio mot låtsas-K, MAC-tabellen, bryggans protokoll, simulatorns brygga och hela vägen mellan simulator, brygga och nod i ett datorprogram. Båda firmware-miljöerna byggs och länkas mot K:s riktiga `libcomm.a`.
- **Inte testat, kräver kort:** HT-COM-H1–H10, det vill säga radio mellan kort, keep-alive, flera hopp, brygga mot riktigt kort och samexistens med K:s kort.
