# BKOS-WiFi-Brug — Integratie in BKOS-NUI

Dit document beschrijft hoe de vier bestanden uit `bkos_code/` worden geïntegreerd
in de bestaande BKOS-NUI firmware.

---

## 1. Bestanden kopiëren

Kopieer de volgende bestanden naar je `BKOS_NUI/` map:

```
bkos_code/hw_bridge.h       → BKOS_NUI/hw_bridge.h
bkos_code/hw_bridge.ino     → BKOS_NUI/hw_bridge.ino
bkos_code/screen_bridge.h   → BKOS_NUI/screen_bridge.h
bkos_code/screen_bridge.ino → BKOS_NUI/screen_bridge.ino
```

---

## 2. `app_state.h` — Scherm-enum uitbreiden

Voeg `SCHERM_BRIDGE` toe aan de `SchermID` enum:

```cpp
enum SchermID {
    SCHERM_MAIN,
    SCHERM_IO,
    SCHERM_CONFIG,
    SCHERM_OTA,
    SCHERM_INFO,
    SCHERM_WIFI,
    SCHERM_BRIDGE,   // ← nieuw toevoegen
};
```

---

## 3. `hardware.ino` — Initialisatie en dispatch

### In `hw_setup()` — bridge initialiseren:

```cpp
#include "hw_bridge.h"

void hw_setup() {
    // ... bestaande init code ...
    bridge_init();
}
```

### In `hw_loop()` — bridge verwerken (vóór touch-dispatch):

```cpp
void hw_loop() {
    bridge_verwerk();   // ← toevoegen vóór de touch-code

    // ... bestaande touch/scherm code ...
}
```

### In de scherm-dispatch switch:

```cpp
#include "screen_bridge.h"

// In de switch(actief_scherm):
case SCHERM_BRIDGE:
    if (herteken) { screen_bridge_teken(); herteken = false; }
    screen_bridge_run(touch_x, touch_y, aanraking);
    break;
```

---

## 4. `nav_bar.ino` — Bridge-knop toevoegen

Voeg een knop toe aan de navigatiebalk (net als de andere schermknoppen):

```cpp
// In nav_bar_teken() — voeg knop toe aan de balk:
ui_nav_knop(x_positie, "Bridge", actief_scherm == SCHERM_BRIDGE);

// In nav_bar_touch() — touch afhandelen:
if (/* knop raakt aan */) {
    actief_scherm = SCHERM_BRIDGE;
    herteken = true;
    return true;
}
```

Pas `x_positie` aan op basis van het aantal bestaande knoppen.

---

## 5. GPIO-pinnen instellen

In `hw_bridge.h` staan de standaard UART-pinnen:

```cpp
#define BRIDGE_UART_RX  4   // GPIO4  = ESP32 RX ← Pi TX
#define BRIDGE_UART_TX  5   // GPIO5  = ESP32 TX → Pi RX
```

Pas deze aan naar vrije pins op jouw ESP32-S3 board als GPIO4/5 al in gebruik zijn.

> UART0 = Serial/debug, UART2 = ATtiny3217 (GPIO16/17). UART1 is voor de bridge.

---

## 6. IO-voedingskanaal instellen (optioneel)

Als je de Pi-voeding via een BKOS IO-kanaal schakelt:

```cpp
// In hw_bridge.h:
#define BRIDGE_IO_VOEDING  12   // vervang 12 door jouw kanaalnummer
```

Dit kanaal wordt aan/uit gezet via `bridge_zet_aan()` en `bridge_zet_uit()`.
Het moet een `SCHAKEL`-type kanaal zijn op een aangesloten module.

---

## 7. UART-communicatieprotocol

### BKOS → Pi (commando's, JSON + newline):

| Commando | Beschrijving |
|----------|-------------|
| `{"cmd":"status"}` | Vraag huidige verbindingsstatus op |
| `{"cmd":"scan"}` | Scan beschikbare WiFi-netwerken |
| `{"cmd":"verbind","ssid":"...","pass":"..."}` | Verbind met netwerk |
| `{"cmd":"stel_standaard_in","ssid":"...","pass":"..."}` | Sla op als standaard netwerk |
| `{"cmd":"vergeet","ssid":"..."}` | Verwijder opgeslagen netwerk |
| `{"cmd":"lijst_bekend"}` | Vraag lijst van bekende netwerken op |
| `{"cmd":"ontkoppel"}` | Verbreek huidige verbinding |
| `{"cmd":"herstart"}` | Herstart de Pi |

### Pi → BKOS (antwoorden + hartslag):

| Bericht | Beschrijving |
|---------|-------------|
| `{"ok":"status","staat":"verbonden","ssid":"...","ip":"...","rssi":-65}` | Status antwoord |
| `{"ok":"scan","netwerken":[{"ssid":"...","rssi":-60},...]}`  | Scan resultaten |
| `{"ok":"verbinding_zoeken","ssid":"..."}` | Verbinding gestart |
| `{"ok":"verbind_klaar","succes":true,...}` | Verbinding geslaagd/mislukt |
| `{"ok":"standaard_ingesteld","ssid":"..."}` | Standaard netwerk opgeslagen |
| `{"ok":"ontkoppeld"}` | Ontkoppeld |
| `{"hartslag":true,"staat":"verbonden","ssid":"...","ip":"...","rssi":-65}` | Automatisch elke 10s |
| `{"err":"omschrijving"}` | Foutmelding |

### Mogelijke `staat`-waarden:

| Waarde | Betekenis |
|--------|-----------|
| `inactief` | Pi klaar maar niet verbonden |
| `verbinding_zoeken` | Bezig met verbinden |
| `verbonden` | Verbonden met extern netwerk |
| `fout` | Verbinding mislukt |

---

## 8. Wachtwoordinvoer via toetsenbord

Het huidige `screen_bridge.ino` biedt nog geen wachtwoordinvoer bij het verbinden vanuit de scanlijst. Om dit volledig te maken:

1. Bij het drukken op "Verbind" → open het bestaande `ui_toetsenbord` overlay
2. Na invoer → roep `bridge_verbind(ssid, ingevoerd_wachtwoord)` aan

Dit volgt hetzelfde patroon als de NAAM-invoer in `screen_io.ino` (sessie 3, taak 22).

Voor netwerken die al in `/etc/bkos-wifi-brug/networks.json` staan (eerder ingevoerd), hoeft geen wachtwoord opnieuw ingevoerd te worden — de Pi gebruikt het opgeslagen wachtwoord.

---

## 9. Opstartsequentie bij gebruik

1. BKOS schakelt IO-kanaal `BRIDGE_IO_VOEDING` aan → Pi krijgt stroom
2. Pi Zero 2 W start op (~30-40 seconden)
3. Pi stuurt eerste hartslag → BKOS zet staat op `BRIDGE_INACTIEF`
4. Als standaard netwerk geconfigureerd: Pi verbindt automatisch
5. BKOS toont status op `SCHERM_BRIDGE`

Bij uitschakelen:
1. Optioneel: `bridge_herstart_pi()` → nette afsluiting
2. BKOS schakelt IO-kanaal uit

---

## 10. Versie / commit

Voeg na integratie toe aan het taakoverzicht in `CLAUDE.md`:

```
| 24 | Sessie 4 | BKOS-WiFi-Brug: WiFi-bridge module via Pi Zero 2 W + UART | ✅ Afgerond |
```

En verhoog het versienummer in `ota.h` en `versie.txt` voor de volgende push.
