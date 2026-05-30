# BKOS-WiFi-Brug — Benodigde Hardware

## Verplichte componenten

### 1. Raspberry Pi Zero 2 W
De Pi Zero 2 W heeft een quad-core ARM Cortex-A53 processor en is aanzienlijk sneller dan de originele Pi Zero W (single-core ARM11). Voor deze applicatie maakt dat verschil in opstarttijd (~30s vs ~70s) en responsiviteit van de WiFi-routingdienst.

**Pi Zero W werkt ook**, maar de langere opstarttijd en tragere verwerking maken de gebruikerservaring minder prettig.

| Winkel | Product | Prijs (richtlijn) |
|--------|---------|-------------------|
| Kiwi Electronics | Raspberry Pi Zero 2 W | ~€18 |
| SOS Solutions | Raspberry Pi Zero 2 W | ~€18 |

- **Kiwi Electronics**: https://www.kiwi-electronics.nl (zoek: "Pi Zero 2 W")
- **SOS Solutions**: https://www.sossolutions.nl (zoek: "Pi Zero 2 W")

> Koop bij voorkeur de versie met gesoldeerde GPIO-headers (40-pin), anders zelf solderen.

---

### 2. USB WiFi Nano-dongle (tweede WiFi-interface)
De Pi Zero 2 W heeft maar één ingebouwde WiFi-chip (BCM43438). Voor gelijktijdig verbinding maken met het havens-WiFi (wlan0) EN een eigen access point uitzenden (wlan1) is een tweede WiFi-adapter nodig.

**Aanbevolen: Edimax EW-7811UN** (RTL8188CUS chipset — uitstekende Linux-ondersteuning)

| Winkel | Product | Prijs (richtlijn) |
|--------|---------|-------------------|
| Bol.com | Edimax EW-7811UN | ~€10 |
| Coolblue | Edimax EW-7811UN | ~€12 |
| Amazon.nl | Edimax EW-7811UN | ~€10 |

Alternatief: **TP-Link TL-WN725N** (ook RTL8188-gebaseerd, breed beschikbaar)

---

### 3. Micro-USB OTG T-splitter (power + data)
De Pi Zero heeft maar één Micro-USB poort voor data (de andere is alleen voeding). Je hebt een OTG T-kabel/adapter nodig om tegelijk:
- De USB WiFi-dongle aan te sluiten (OTG data)
- Stroom toe te voeren (micro USB power)

**Zoekterm**: "Micro USB OTG T-splitter power + data" of "Pi Zero OTG hub"

| Winkel | Product | Prijs (richtlijn) |
|--------|---------|-------------------|
| Kiwi Electronics | Micro USB OTG hub / T-splitter | ~€5–8 |
| Tinytronics | Micro USB OTG T-kabel | ~€4 |
| AliExpress | Micro USB OTG T-splitter | ~€2–3 |

- **Tinytronics**: https://www.tinytronics.nl (zoek: "micro usb otg")
- **Kiwi Electronics**: https://www.kiwi-electronics.nl (zoek: "zero OTG")

---

### 4. Micro SD-kaart (minimaal 8 GB, Class 10 / A1)
Aanbevolen: SanDisk Ultra 16 GB A1 of vergelijkbaar.

---

### 5. Bedrading UART (3-dradige verbinding, 3,3V logica)
Drie korte draden van de Pi GPIO naar de ESP32:
- Pi GPIO14 (TXD) → ESP32 GPIO4 (RX, via `hw_bridge.h` aanpasbaar)
- Pi GPIO15 (RXD) ← ESP32 GPIO5 (TX, via `hw_bridge.h` aanpasbaar)
- Pi GND → ESP32 GND (gemeenschappelijke massa)

> **Belangrijk**: Beide systemen werken op 3,3V logica — geen spanningsdeler of level-shifter nodig.

---

## Voedingsschakeling Pi via BKOS

De Pi Zero 2 W heeft ~5V/600mA nodig bij rustig gebruik en kan pieken naar ~1A tijdens opstarten/WiFi-transmissie.

### Optie A — Via BKOS IO-kanaal (aanbevolen)
Gebruik een SCHAKEL8-module of een los MOSFET/relaismodule op een BKOS IO-kanaal:
- IO-kanaal stuurt een P-channel MOSFET of 5V-relais aan
- Pi 5V voeding loopt via dat kanaal
- In `hw_bridge.h`: stel `BRIDGE_IO_VOEDING` in op het kanaalnummer

### Optie B — Altijd aan
Sluit de Pi rechtstreeks aan op de 5V-rail van het boordnet. Simpeler, maar de Pi loopt dan altijd mee.

---

## Pinout Pi Zero GPIO-header (relevant)

```
Pin 1  = 3,3V         Pin 2  = 5V
Pin 6  = GND          Pin 8  = GPIO14 (TXD / UART TX)
Pin 10 = GPIO15 (RXD / UART RX)
```

Aanzicht vanaf de SD-kaartkant van de Pi Zero, header linksboven.
