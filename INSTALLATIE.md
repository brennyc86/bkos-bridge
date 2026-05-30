# BKOS-WiFi-Brug — Installatiehandleiding

## Stap 1 — Raspberry Pi OS Lite flashen

1. Download de **Raspberry Pi Imager**: https://www.raspberrypi.com/software/
2. Kies: **Raspberry Pi OS Lite (64-bit)** — geen desktop nodig
3. Klik op het tandwiel (⚙️) voor geavanceerde opties:
   - **Hostname**: `bkos-wifi-brug`
   - **SSH inschakelen**: ✓ (wachtwoord of sleutel)
   - **WiFi instellen**: jouw thuisnetwerk (tijdelijk, voor de installatie)
   - **Locale**: NL, tijdzone Europe/Amsterdam
4. Flash naar de Micro SD-kaart

---

## Stap 2 — Eerste opstart

1. Sluit de USB WiFi-dongle aan via de OTG T-splitter
2. Stop de SD-kaart in de Pi
3. Verbind via de OTG T-splitter de voeding (5V micro-USB)
4. De Pi start op en verbindt met jouw thuisnetwerk
5. Zoek het IP-adres op via je router of gebruik:
   ```
   ping bkos-wifi-brug.local
   ```
6. SSH in:
   ```
   ssh pi@bkos-wifi-brug.local
   ```

---

## Stap 3 — Repository klonen en installeren

```bash
sudo apt-get update
sudo apt-get install -y git
git clone https://github.com/brennyc86/bkos-wifi-brug.git
cd bkos-wifi-brug
chmod +x install.sh
sudo bash install.sh
```

Het script vraagt om:
- **AP-netwerknaam (SSID)**: de naam die jouw eigen apparaten zien, bijv. `Boot-WiFi`
- **AP-wachtwoord**: minimaal 8 tekens, bijv. `BoordjeBoot2025`
- **Standaard extern netwerk** (optioneel): bijv. het WiFi-netwerk thuis dat je al kent

---

## Stap 4 — UART bedrading

Maak drie verbindingen tussen Pi en ESP32:

| Pi Zero pin (GPIO-header) | Verbindt met    | ESP32 GPIO |
|--------------------------|-----------------|------------|
| Pin 8 — GPIO14 (TX)      | ESP32 RX        | GPIO4      |
| Pin 10 — GPIO15 (RX)     | ESP32 TX        | GPIO5      |
| Pin 6 — GND              | ESP32 GND       | GND        |

> De GPIO-pinnen op de ESP32 zijn instelbaar via `BRIDGE_UART_RX` en `BRIDGE_UART_TX` in `hw_bridge.h`.

---

## Stap 5 — Herstart Pi

```bash
sudo reboot
```

Na de herstart:
- **wlan0** verbindt automatisch met het ingestelde standaard netwerk (of wacht op een opdracht van BKOS)
- **wlan1** zendt het eigen AP-netwerk uit op IP `192.168.4.1`
- De BKOS-WiFi-Brug service start automatisch en stuurt elke 10 seconden een hartslag naar de ESP32

---

## Stap 6 — Controleren

SSH terug in na herstart:

```bash
# Service status
sudo systemctl status bkos-wifi-brug

# Live log
sudo journalctl -u bkos-wifi-brug -f

# Controleer interfaces
ip addr show
```

Verwachte output `ip addr show`:
- `wlan0`: IP van het externe netwerk (havens-WiFi)
- `wlan1`: `192.168.4.1/24` (eigen AP)

---

## Netwerk toevoegen / wijzigen

Netwerken worden opgeslagen in `/etc/bkos-wifi-brug/networks.json`. Je kunt dit ook handmatig bewerken:

```json
{
  "standaard": "HavenWiFi",
  "bekend": {
    "HavenWiFi": "havenWachtwoord123",
    "ThuisWiFi": "thuisWachtwoord456"
  }
}
```

Na bewerken:
```bash
sudo systemctl restart bkos-wifi-brug
```

---

## Problemen oplossen

### wlan1 verschijnt niet
- Controleer of de USB WiFi-dongle via de OTG T-splitter is aangesloten
- `lsusb` moet de dongle tonen
- `dmesg | grep usb` voor details

### Pi start niet verbinding
- Check `/etc/wpa_supplicant/wpa_supplicant-wlan0.conf`
- `sudo wpa_cli -i wlan0 status`

### UART werkt niet
- Controleer of UART is ingeschakeld: `ls /dev/serial0`
- Controleer bedrading: Pi TX → ESP32 RX (gekruist!)
- Test: `sudo minicom -D /dev/serial0 -b 9600`
