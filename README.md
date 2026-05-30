# BKOS-WiFi-Brug

WiFi-bridge module voor de **BKOS-NUI boordcomputer**.

Verbindt de boot met externe WiFi-netwerken (haven, marina, jachthaven) en
zendt die verbinding uit als een eigen access point — zodat alle apparaten
aan boord altijd verbinding maken met hetzelfde vertrouwde netwerk.

Aangestuurd door de BKOS ESP32-S3 boordcomputer via UART.

---

## Hoe werkt het?

```
[Haven WiFi]  ←→  [Pi wlan0 - client]
                        │ NAT/routing
              [Pi wlan1 - access point "Boot-WiFi"]
                        │
              [Telefoon / Laptop / Tablet]

[BKOS ESP32] ←→ [Pi UART GPIO14/15] ← commando's & status
```

- **wlan0** (ingebouwd WiFi): verbindt met het externe netwerk (haven, thuis)
- **wlan1** (USB WiFi-dongle): zendt jouw eigen AP uit met vaste SSID/wachtwoord
- **UART**: BKOS stuurt commando's (verbind, scan, stel standaard in) en ontvangt status

---

## Bestanden

| Bestand | Beschrijving |
|---------|-------------|
| `HARDWARE.md` | Benodigde hardware + Nederlandse winkels |
| `INSTALLATIE.md` | Stap-voor-stap installatiegids |
| `BKOS_INTEGRATIE.md` | Hoe de BKOS-NUI firmware te koppelen |
| `install.sh` | Geautomatiseerd installatiescript |
| `config/hostapd.conf` | Access point configuratie |
| `config/dnsmasq.conf` | DHCP/DNS configuratie |
| `service/bkos_wifi_brug.py` | Hoofdservice (Python 3) |
| `service/bkos-wifi-brug.service` | Systemd service definitie |
| `bkos_code/hw_bridge.h/.ino` | ESP32 UART communicatiemodule |
| `bkos_code/screen_bridge.h/.ino` | ESP32 bedieningsscherm |

---

## Snelstart

```bash
# Op de Pi (na SSH):
git clone https://github.com/brennyc86/bkos-wifi-brug.git
cd bkos-wifi-brug
sudo bash install.sh
sudo reboot
```

Zie `INSTALLATIE.md` voor volledige instructies.

---

## Gekoppeld project

Hoofd boordcomputer firmware: https://github.com/brennyc86/BKOS-NUI
