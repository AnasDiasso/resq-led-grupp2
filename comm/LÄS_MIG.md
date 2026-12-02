# comm – kommunikationsbibliotek från Grupp K (version 0.7.0, API v0.3)

Levererat 2026-11-30 till Grupp G. Ersätter alla tidigare versioner.

## Vad ni får

- `src/comm_api.h`: gränssnittet. **Det är den enda fil ni inkluderar och anropar.**
- `src/esp32/libcomm.a`: kommunikationslagret, färdigkompilerat.
- `src/comm_beroenden.cpp`: talar bara om för Arduino att biblioteket använder WiFi. Den innehåller ingen kod.

Hur kommunikationen fungerar internt sköter Grupp K. Ändringar i gränssnittet begärs via ett ärende i gränssnittsspecifikationen.

## Installation

1. Installera **ESP32-paketet version 3.3.7** (Espressif Systems) i Arduino IDE via Boards Manager. Biblioteket är kompilerat för just den versionen.
2. Välj kortet "ESP32 Dev Module".
3. Ta bort en eventuell äldre `comm`-mapp. Packa sedan upp den nya mappen `comm` i er Arduino-biblioteksmapp (normalt `Dokument/Arduino/libraries/comm`), eller använd Sketch → Include Library → Add .ZIP Library.
4. Skriv `#include "comm_api.h"` i sketchen.

**Alla noder i nätet måste köra samma version (0.7.0).** Annars hittar noderna inte gatewayn.

## Användning

```cpp
#include "comm_api.h"

void ta_emot(uint8_t src_id, uint8_t msg_type, const uint8_t *data, uint8_t len) {
    // Kopiera data om ni behöver den senare. Pekaren gäller bara under anropet.
}

void nodstatus(uint8_t node_id, bool is_alive) {
    // false = noden har försvunnit, true = den är tillbaka
}

void setup() {
    comm_init(1);                         // denna nods ID (1, 2 eller 3)
    comm_register_rx_callback(ta_emot);
    comm_register_status_callback(nodstatus);
}

void loop() {
    comm_update();                        // MÅSTE anropas i varje varv
    // egen kod, utan långa delay()

    // Exempel: skicka till servern
    // uint8_t data[2] = {1, 42};
    // comm_send(COMM_NODE_SERVER, 1, data, sizeof data);
}
```

Funktionerna, parametrarna och felkoderna beskrivs i `comm_api.h` och i specifikationen, avsnitt 1.

## Till servern (nod-ID 0)

`comm_send(COMM_NODE_SERVER, typ, data, len)` skickar meddelandet genom kedjan till gateway-noden (nod-ID 4). Gatewayn skickar det vidare till servern över Wi-Fi, enligt förslaget i ärende Ä-007:

```
POST http://<serverns IP>:8080/api/meddelande
Content-Type: application/json

{"src": 1, "type": 1, "seq": 123, "data": "0A1B2C"}
```

- `src`: nod-ID för noden som skickade.
- `type`: er meddelandetyp (1–127).
- `seq`: K:s sekvensnummer, unikt per avsändare.
- `data`: era bytes i hex. Gatewayn tolkar dem inte.

Servern ska svara **200 OK**. Där slutar K:s ansvar. **Servern bygger Grupp G.** Vill ni ha ett annat protokoll, en annan port eller ett annat format, svara på Ä-007.

### Så ansluts serverdatorn (ingen router behövs)

Gatewayn skapar ett eget Wi-Fi-nät på kanal 1. Serverdatorn ansluter till det:

1. Anslut datorns Wi-Fi till nätet **GruppK-gateway**. Lösenordet får ni av Grupp K.
2. **Windows: sätt nätverksprofilen till "Privat"** (Inställningar → Nätverk och internet → Wi-Fi → GruppK-gateway → Typ av nätverksprofil → Privat). Annars blockerar brandväggen servern.
3. Servern ska lyssna på **port 8080** på alla nätverkskort (0.0.0.0), sökväg `/api/meddelande`.
4. Datorn får en IP-adress av gatewayn (192.168.4.x). **Gatewayn hittar serverdatorn själv**, även om andra enheter är anslutna. Ni behöver inte ställa in någon adress.

Datorn har inget internet via gatewayns nät, men det behöver inte servern. Är ingen server nåbar sparar gatewayn upp till 32 meddelanden (cirka 30 sekunder) och skickar dem när servern är tillbaka.

## Regler som måste följas

- **Anropa `comm_update()` i varje varv av `loop()`.** Alla callbacks körs därifrån. Blockerar er kod i mer än cirka 2 s ger andra noder upp att skicka till er. Blockerar den i mer än cirka 6 s rapporterar grannarna noden som försvunnen. Använd alltså `millis()` i stället för långa `delay()`.
- **Nod-ID:** nod 1, 2 och 3 i prototypen. ID 4 är gatewayn (Grupp K:s kort), 0 är servern och 255 är broadcast (utan kvittens).
- **Kedjan 1 – 2 – 3 – 4:** nod 1 når nod 3 via nod 2, och servern via 2, 3 och gatewayn. Ni anger bara slutmottagarens ID.
- **Sensorer:** använd **ADC1**-stift (GPIO 32–39). ADC2 fungerar inte när radion används.
- **Meddelandetyper:** 1–127 är era. Max 240 byte data per meddelande.
- **Efter uppstart:** vänta tills `status_callback` har rapporterat grannen som uppe innan ni skickar. Ett meddelande som skickas under de första sekunderna kan annars gå förlorat.

## Vad som ingår och vad som inte ingår

| Ingår (testat på hårdvara 2026-11-30) | Ingår inte än |
|---|---|
| Kedja 1 → 2 → 3, 0 % förlust, cirka 5 ms per hopp | Leveransbesked per meddelande (Ä-005): kommer när ärendet är beslutat |
| ACK per hopp, timeout och omsändning | Dynamisk omrouting och prioritetskö: planerat till M4 |
| Keep-alive: försvunnen nod rapporteras efter cirka 6–7 s | |
| Statistik via `comm_get_stats()` | |
| **Nytt:** `comm_send(0, …)` till servern via gatewayn och dess eget Wi-Fi-nät. 0 förlorade meddelanden på 2 minuter från alla tre noder, cirka 70–80 ms från gateway till server. | |

Frågor tas via gränssnittsansvarig: Mhdali Zaghmout (K).
