# Ärenden till Grupp K (utkast)

## Ä-001: meddelandetyp för resQ:s larm

Vi använder följande meddelandetyper:

| Typ | Namn | Data | Mottagare |
|---|---|---|---|
| 16 | `RESQ_MSG_ALARM` | 14 byte: kommando (1 = larm, 2 = avstängning), nod, nonce (4 byte LE), HMAC-SHA256-tagg (8 byte) | `COMM_NODE_BROADCAST` |
| 17 | `RESQ_MSG_HELLO` | 1 byte: nodnumret. Skickas varannan sekund från varje nod. | `COMM_NODE_BROADCAST` |
| 2 | `RESQ_MSG_EMPTY_STATUS` | 1 byte: 0 = okänt (sensorn inte redo), 1 = tomt, 2 = någon är där (mmWave) | `COMM_NODE_BROADCAST` och `COMM_NODE_SERVER` |
| 3 | `RESQ_MSG_NODE_STATUS` | 1 byte: 0 = fel, 1 = aktiv | `COMM_NODE_BROADCAST` och `COMM_NODE_SERVER` |
| 4 | `RESQ_MSG_PASSAGE_STATUS` | 2 byte: antal personer, uint16 little-endian | `COMM_NODE_BROADCAST` och `COMM_NODE_SERVER` |

Typ 2–4 skickas när statusen ändras och annars var 30:e sekund, från varje nod. De är inte signerade och styr inga larm eller lampor.

Typ 17 behövs för att visa vilka kort som är uppkopplade. Er statuscallback anropas bara när en nod tappas eller kommer tillbaka, inte när den hörs första gången. **Fråga:** kan `comm_register_status_callback` även anropas med `true` första gången en nod hörs? Då kan vi ta bort typ 17.

Larmpaketet (16) är signerat av oss. Biblioteket behöver inte tolka någon av datan. Typ 2–4 skickas även till `COMM_NODE_SERVER` i gatewayns JSON-format (Ä-007). **Fråga:** når `comm_send(COMM_NODE_SERVER, …)` gatewayn från våra ID 5–22, eller bara från era 1–3?

## Nytt ärende: MAC-adresser för resQ:s kort (API 0.3 lovar ID 1–32)

**Bakgrund.** `comm_api.h` (Ä-006) säger att nod-ID 1–32 gäller. I `libcomm.a` 0.7.0 har MAC-tabellen bara era fyra kort (`comm_nodes_count()` = 4). `comm_update()` slänger allt från en MAC som inte finns i tabellen. Våra 18 kort och bryggnoden kan därför inte ta emot något från varandra.

**Vi ber om** något av följande:

1. En ny `libcomm.a` där tabellen innehåller våra kort enligt listan nedan, eller
2. ett sätt att ge tabellen utifrån, till exempel en svag (`weak`) tabell eller en funktion `comm_add_node(id, mac)` före `comm_init`.

**Våra ID** (K-ID = vår nod + 4, så att era ID 1–4 inte påverkas):

| K-ID | resQ | MAC |
|---|---|---|
| 5–22 | nod 1–18 | *(fylls i från `src/comm_resq/nodes_mac.h` när korten är avlästa)* |
| 32 | bryggnod mot simulatorn | *(fylls i)* |

**Tills vidare** länkar vi en egen ersättning för modulen `comm_nodes` (samma fem symboler, era fyra MAC oförändrade på ID 1–4). Inga av era filer är ändrade. Den tas bort när ni levererar.

**Frågor:**

- ESP-NOW tillåter högst 20 peers, och `comm_init` lägger till en per ID med MAC. Med 23 MAC (4 + 18 + brygga) blir det för många. Hur vill ni hantera det? För oss räcker broadcast.
- Planeras vidaresändning av broadcast eller routing för ID ≥ 5 (M4)?
- Är det OK att vi använder kanal 1 och samma nät som er kedja 1–2–3–4 samtidigt?
