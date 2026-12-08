# Testfall: koppling till Grupp K:s kommunikationsbibliotek (HT-COM)

Gäller `src/radio_comm.*`, `src/comm_resq/`, `src/bridge/` och `BridgeBoard` i `sim/server.py`.
Bakgrund och begränsningar: [comm_k_integration.md](comm_k_integration.md).

Datortesterna körs med `sh host_test/run_extra.sh`. Det skriver en `RESULT`-rad per testfall.
Testfallen HT-COM-H1 och framåt kräver riktiga kort och är **inte testade**.

## Datortester (automatiska)

| ID | Titel | Beskrivning | Steg | Förväntat resultat |
|---|---|---|---|---|
| HT-COM-01 | K-ID för noder och brygga | Varje nod i topology.json får ett K-ID som K:s bibliotek godtar och som inte krockar med K:s kort. | För varje nod: räkna ut K-ID = nod + 4 och tillbaka. Kontrollera bryggan och meddelandetypen. | K-ID inom 1–32, aldrig 1–4 eller 32, inga dubbletter. Bryggan = 32. `RESQ_MSG_ALARM` inom 1–127. Paketet (14 byte) ryms i 240. |
| HT-COM-02 | MAC-tabellen | Vår ersättning för K:s `comm_nodes` behåller K:s fyra MAC och tål tomma rader. | Fråga `comm_nodes_*` om K-ID 0–33, K:s MAC, nollor, broadcast och NULL. | K:s fyra MAC oförändrade på K-ID 1–4. Antal = 32. Nollor, broadcast och NULL ger 0. Varje ifylld MAC leder tillbaka till sitt K-ID. |
| HT-COM-03 | sendAlert | Larm skickas via `comm_send` och tas emot en gång. | `sendAlert(7)` och kör `update()` i 50 ms. Loopback tillbaka. | 3 kopior: broadcast, typ `RESQ_MSG_ALARM`, 14 byte, identiska och signerade. Mottagning ger exakt ett ALERT från nod 7. |
| HT-COM-04 | sendCancel | Avstängning går samma väg. | Som 03 med `sendCancel(7)`. | Som 03 med CANCEL. |
| HT-COM-05 | Nonce aldrig 0 | `esp_random()` kan ge 0. | Låt låtsas-`esp_random` svara 0 och skicka ett larm. | Paketets nonce ≠ 0. |
| HT-COM-06 | Ändrad bit | Varje ändrad bit i paketet avvisas. | Vänd var och en av 112 bitar och leverera paketet. | Inget av de 112 godkänns. Det oförändrade godkänns. |
| HT-COM-07 | Dubblett och uppspelning | Samma paket flera gånger, även via en annan K-nod. | Leverera samma paket 3 gånger, sedan från K-ID 32, sedan ett nytt nonce. | 1, 0 och 1 meddelanden. |
| HT-COM-08 | Fel typ, längd, nyckel och kommando | Allt som inte är vårt larmpaket avvisas. | Leverera typ 1, 15, 17 och 127, längd 13, 15 och 0, fel nyckel och kommando 3. | Inget godkänns, och statistiken räknar varje orsak. Ett riktigt paket går fram efteråt. |
| HT-COM-09 | Avsändare ur paketet | K:s `src_id` används inte som nod. | Leverera paket för nod 9, 15, 12 och 1 från K-ID 32, 32, 5 och 4. | Mottagen avsändare = nod i paketet. |
| HT-COM-10 | Callbacks från `comm_update` | Ingen kritisk sektion behövs. | Lägg ett paket i luften och kör `poll()` före och efter `update()`. | Före: inget. `update()` anropar `comm_update()` en gång. Efter: meddelandet finns. |
| HT-COM-11 | Statuscallback | Keep-alive-händelser tas emot. | Rapportera nod 6 uppe och nere, och 32 uppe. | linkUp = 2, linkDown = 1 (loggas som `EVT LINK <K-ID> up/down`). |
| HT-COM-12 | Fel från `comm_send` | Noden klarar `COMM_ERR_QUEUE_FULL` och många larm samtidigt. | Låt `comm_send` svara fel, skicka och skicka sedan igen utan fel. Skicka 20 larm i rad. | Felen räknas, och sändningen fungerar efteråt. Alla 20 första kopior skickas. |
| HT-COM-13 | Samma resultat som sladd | Larm via CommRadio ger samma läge som larm via Serial (det simulatorn gör med sladdkopplade kort). | För alla 306 par (mottagare, larmande nod): en nod får larmet via CommRadio (signerat som från bryggan), en annan via `a<nod>`. Stäng sedan av via radio. | Samma larmmängd och samma lampa. EVACUATION. Avstängning släcker. |
| HT-COM-14 | Knappen | Eget larm går ut via K:s bibliotek och upprepas. | Tryck på knappen på nod 5 och kör 11 s. | 3 kopior av ALERT från nod 5 direkt, 3 till efter 10 s. |
| HT-COM-15 | Bryggans radprotokoll | `TX`/`RX`-raderna i `bridge_proto`. | Tolka giltiga, gemena, korta, långa och felaktiga rader samt för långa rader. | Giltiga ger rätt 14 byte. Övriga avvisas. RX-raden formateras som `RX <K-ID> <28 HEX>`. |
| HT-COM-16 | nodes_mac.h vid kompilering | Felaktiga rader i MAC-filen ska inte gå att bygga. | Kompilera `comm_nodes_resq.c` med 8 olika `nodes_mac.h`. | Bygger: en nod, bryggan på 32, den riktiga filen. Stoppas: K-ID 4, K-ID 1, K-ID 33, K-ID ≠ nod + 4, samma K-ID två gånger. |
| HT-COM-29 | "Jag lever" från noden | `CommRadio::enableHello` och bryggans `HELLO`-rad. | Kör 1 s utan `enableHello`, slå på för nod 10, kör 10 s. Ta emot en HELLO från en annan nod. Formatera bryggans rad. | Inget utan `enableHello`. Sedan broadcast, typ `RESQ_MSG_HELLO` (17), 1 byte = 10, en direkt och sedan varannan sekund (6 st). Inkommande HELLO blir inget larm. Raden blir `HELLO 14`. Bryggans statusrad: NODE_STATUS aktiv från K-ID 11 blir `STATUS 11 3 01`, PASSAGE_STATUS 300 från 12 blir `STATUS 12 4 2C01`. Tom data och för liten buffert ger ingen rad. |
| HT-COM-30 | Tappade noder i CommRadio | `pollPeer`: vilka noder som hörs och vilka som har tappats. | Egen HELLO i loopback, HELLO från nod 10 i 6 s, tystnad 6 s, 7,5 s och 20 s, HELLO igen, K:s `LINK down` för 10, `LINK down` för nod 8 (aldrig hörd) och K:s kort 3, `LINK up` för 8, HELLO med fel längd. | Egen HELLO ger inget. Nod 10: hörs, inget efter 6 s, tappad efter 7 s (en gång), hörs igen, tappad direkt vid `LINK down`. Nod 8 och K:s kort tappas inte. `LINK up` ger hörs. Fel längd räknas som annan typ. |
| HT-COM-32 | Statusmeddelanden | `NodeMessaging` ovanpå `CommRadio`: NODE_STATUS (3), EMPTY_STATUS (2), PASSAGE_STATUS (4). | Skicka aktiv, samma igen, fel, vänta 29 s och 30 s. EMPTY_STATUS med `comm_send`-fel, nytt försök efter 0,5 s och 1 s. PASSAGE_STATUS 300 och -4. Ta emot från nod 9, ogiltigt värde, fel längd, K:s kort 3 och bryggan. | Varje status går som broadcast och till servern (0), direkt vid ändring och var 30:e sekund, högst en sändning per 20 ms. Efter fel: nytt försök tidigast efter 1 s, ändringen tappas inte. 300 = `2C 01`, negativt = 0. Nod 9 lagras. Ogiltiga, K:s kort och bryggan ignoreras. Inget blir larm. |
| HT-COM-33 | Status i simulatorn | `STATUS`-raderna från bryggan visas i simulatorn (`sim/test_bridge.py`). | `STATUS 11 3 01`, `11 2 02`, `12 4 2C01`, samma igen, `11 3 00`. K:s kort 3, bryggan 32 och fyra ogiltiga rader. | Nod 7: aktiv, upptaget. Nod 8: 300 personer. Samma igen ritar inte om. Fel syns och loggas som varning. K:s kort och bryggan ignoreras, ogiltiga räknas som `bad` och ändrar inget. Inget skickas till bryggan. `--echo` skriver en läsbar förklaring efter raden, t.ex. `STATUS 11 3 01   (nod 7: aktiv)` och `RX 11 0207…   (avstängning från nod 7 (via nod 7))`. |
| HT-COM-34 | `--echo` visar ändringar | Terminalen med bryggan ska inte fyllas av "jag lever" och upprepad status (`sim/test_bridge.py`). | `HELLO 11` två gånger, `STATUS 11 3 01` två gånger, `STATUS 11 3 00`, `TXOK`, 7 s tystnad. Samma med `--echo-all`. | `--echo`: ingen HELLO-rad, `STATUS 11 3 01` en gång, `11 3 00 (nod 7: fel)`, "nod 7 är uppkopplad" och "nod 7 hörs inte längre", `TXOK`. `--echo-all`: varje rad. |
| HT-LED-30 | Tappad nod i vägvalet | `NodeController` med alla 18 noder: en tappad nod (`PEER_LOST`) är osäker väg. | Larm på 3 (nod 7 går via 10). Alla får höra att nod 10 är tappad, sedan att den hörs igen. | Alla noder har nod 10 som tappad, lampan = `lampFor(computeRoute(…, lost))`, ingen väg går via 10. Minst en lampa byter. När nod 10 hörs igen är allt som förut. (`host_test/extra_test.cpp`) |
| HT-COM-21 | TX vid virtuellt larm | Simulatorn signerar för den virtuella noden. | Klicka på nod 9 två gånger. | Rad 1: `TX` + 28 hex = ALERT från 9 med giltig HMAC. Rad 2: CANCEL från 9. |
| HT-COM-22 | RX ger larm | Ett larm från radion tillämpas och skickas inte tillbaka. | `RX 11 <ALERT nod 7>`, klicka på 7, `RX 11 <CANCEL nod 7>`, `RX 32 <ALERT nod 15>`. | Larm 7 (origin radio), nod 7 räknas som riktigt kort och klicket skickar inget. Avstängning släcker. Nod 15 larmar men är inget riktigt kort. Inga TX-rader. |
| HT-COM-23 | HMAC-fel ignoreras | Simulatorn kontrollerar HMAC (bryggan gör det inte). | 28 ändrade paket, fel nyckel och 8 trasiga rader. Sist det rätta paketet. | Inget larm förrän det rätta paketet. |
| HT-COM-24 | Dubbletter och ekon | Eget paket som kommer tillbaka tillämpas inte. | Samma RX 3 gånger, rensa, spela upp igen. Klicka 9 på och av, skicka tillbaka det egna ALERT. | 1 larm, uppspelningen ignoreras. Ekot tänder inte 9 igen och ger ingen ny TX. |
| HT-COM-25 | Upprepning | Broadcast utan ACK upprepas som i noden. | Larma 3 och 9 och flytta tiden 5 s, 10,5 s, rensa, 2,5 s, 30 s. | Ny ALERT för båda efter 10 s (nya nonce). Rensa ger CANCEL för båda, och CANCEL igen efter 2 s. Sedan tyst. |
| HT-COM-26 | READY, LINK, ERR | Pågående larm skickas när bryggan blir redo. | Larma 6 innan bryggan är redo, sedan `BRIDGE READY`, `LINK 9 down` och `ERR ...`. | Inget före READY, sedan ALERT för 6. LINK loggas som "K-ID 9 (nod 5) tappad". ERR räknas. |
| HT-COM-27 | Hela vägen | Simulator → brygga → "radio" → riktig NodeController + CommRadio (låtsas-K) → tillbaka. Noden får **inga** larm över sladden. | Larmmängderna [9], [9,15], [15], [8], [8,10,12], []. Tryck sedan på nodens knapp. | För varje mängd: kortets lampa = simuleringens (MATCH_GRACE_S, `match == true`). Knappen: larmet når simuleringen via bryggan, noden räknas som riktigt kort och bryggan skickar inget tillbaka. |
| HT-COM-28 | Gröna ringar | Simulatorn visar vilka kort som är uppkopplade på radion. | `HELLO 14`, `HELLO 12`, `HELLO 3`, `HELLO 32`, en HELLO till, tiden +8 s med bara nod 10, nod 8 igen, `LINK 14 down`. | Nod 10 och 8 får grön ring (`radio = true`), K:s kort och bryggan ignoreras. Upprepad HELLO ritar inte om. Nod 8 blir grå efter 7 s utan HELLO och loggas, och grön igen när den hörs. `LINK down` ger grått direkt. |
| HT-COM-31 | Tappad nod i simuleringen | Simulatorn räknar vägarna utan tappade kort, som korten gör. | Larm på 3, `HELLO 14` (nod 10), `LINK 14 down`, `HELLO 14`. | Nod 10 visas som tappad (inte borttagen), ingen väg går genom den och nod 7 får samma läge som `routing.compute({3}, blocked={10})`. Tillbaka: nod 7 går via 10 igen. `test_sim.py` jämför dessutom C++ och Python med tappade noder i 606 scenarier. |

**Mutationskontroll (gjord 2026-12-02, inte automatisk):** 10 avsiktliga fel infördes ett i taget i en kopia av koden:

| Infört fel | Fångas av |
|---|---|
| Typkontrollen bort | 08 |
| Avsändaren tas ur K:s `src_id` | 09, 10, 13, 27 |
| Nonce 0 tillåts | 05 |
| Ekokontrollen bort | 24 |
| HMAC-kontrollen bort i simulatorn | 23 |
| En byte i K:s MAC ändrad | 02 |
| Radiolarm skickas ut igen | 22, 24 |
| 1 kopia i stället för 3 | 03, 04, 12, 14 |
| Dubblettkontrollen bort i simulatorn | 24 |
| Längdkontrollen bort | 08 |

## Kräver riktiga kort (EJ TESTADE)

Förutsättningar: `src/comm_resq/nodes_mac.h` ifylld för de kort som används. Samma tabell och samma `GROUP_KEY` på alla kort. Byggt med `platformio.ini` (Arduino 3.3.7).

| ID | Titel | Steg | Förväntat resultat |
|---|---|---|---|
| HT-COM-H1 | MAC och K-ID vid start | Ladda upp till ett kort och öppna Serial Monitor. | `K:s comm 0.7.0 klar. Nod N = K-ID N+4`, `MAC: ...` och **ingen** `VARNING` om MAC-tabellen. |
| HT-COM-H2 | Larm över radio mellan två kort | Två noder inom räckhåll. Tryck på knappen på den ena. | Den andra skriver `EVT ALARM_ON <nod> radio` inom 1 s och visar samma lampa som simulatorn för den larmmängden. Avstängning (tryck igen) släcker efter blinkningen. |
| HT-COM-H3 | Fel nyckel | Ett kort med annan `GROUP_KEY` larmar. | Inget annat kort reagerar. |
| HT-COM-H4 | Kort utanför tabellen | Ett kort vars MAC inte står i `nodes_mac.h` larmar. | Varning vid start. Inget annat kort reagerar (K:s bibliotek slänger paketet). |
| HT-COM-H5 | Keep-alive | Två kort igång. Dra ur strömmen på det ena och sätt tillbaka den. | Det andra skriver `EVT LINK <K-ID> down` efter cirka 6–7 s och `EVT LINK <K-ID> up` när kortet är tillbaka. |
| HT-COM-H6 | Flerhoppsrouting | Tre kort på rad där det första och det sista inte når varandra. Larma på det första. | **Väntat utfall med bibliotek 0.7.0: det sista kortet får INTE larmet.** K skickar inte broadcast vidare och routar inte K-ID ≥ 5 över flera hopp (se comm_k_integration.md). Testet dokumenterar begränsningen tills den är löst. |
| HT-COM-H7 | Brygga mot riktigt kort | Bryggan på USB (`--bridge`), en nod inom räckhåll. Klicka på en virtuell nod i simulatorn. | Kortet skriver `EVT ALARM_ON <nod> radio`. Är kortet också sladdkopplat (`--port`) visar simulatorn "stämmer". |
| HT-COM-H8 | Riktigt kort mot simulatorn | Samma uppsättning. Tryck på kortets knapp. | Simulatorn loggar "Larm från nod N (radio, K-ID N+4)", och bryggrutan listar kortet som "riktigt kort på radion". |
| HT-COM-H9 | Samexistens med K:s kort | Våra kort och K:s kedja 1–2–3–4 igång samtidigt. | K:s kedja fungerar som förut. Våra kort reagerar inte på K:s trafik och tvärtom. |
| HT-COM-H10 | Loopens svarstid | Kör en nod en längre stund med mmWave-sensorn ansluten. | Ingen `EVT LINK ... down` hos grannarna utan anledning (loopen blockerar aldrig mer än 2 s). |
