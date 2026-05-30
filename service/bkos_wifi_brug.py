#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
BKOS-WiFi-Brug - WiFi bridge service voor BKOS boordcomputer
Communiceert via UART met de ESP32, beheert WiFi-verbindingen.

UART protocol: newline-delimited JSON, 9600 baud
Pi GPIO14 (TX) → ESP32 RX
Pi GPIO15 (RX) → ESP32 TX
"""

import serial
import json
import subprocess
import threading
import time
import os
import sys
import logging
import signal
from pathlib import Path

# ── Configuratie ──────────────────────────────────────────────────────────────
UART_DEV   = "/dev/serial0"
UART_BAUD  = 9600
CONFIG_DIR = "/etc/bkos-wifi-brug"
NETWORKS_FILE = f"{CONFIG_DIR}/networks.json"
STA_IFACE  = "wlan0"   # Built-in WiFi  → client naar extern netwerk
AP_IFACE   = "wlan1"   # USB WiFi dongle → access point voor apparaten
HARTSLAG_INTERVAL = 10  # seconden

logging.basicConfig(
    level=logging.INFO,
    format="%(asctime)s [%(levelname)s] %(message)s",
    handlers=[logging.StreamHandler(sys.stdout)]
)
log = logging.getLogger("bkos-wifi-brug")


def run(cmd, timeout=15):
    """Voer shell-commando uit. Geeft (rc, stdout, stderr)."""
    try:
        r = subprocess.run(
            cmd, shell=isinstance(cmd, str),
            capture_output=True, text=True, timeout=timeout
        )
        return r.returncode, r.stdout.strip(), r.stderr.strip()
    except subprocess.TimeoutExpired:
        return -1, "", "timeout"
    except Exception as e:
        return -1, "", str(e)


# ── Netwerkbeheer ─────────────────────────────────────────────────────────────

class NetwerkBeheer:
    def __init__(self):
        self.staat     = "inactief"   # inactief | verbinding_zoeken | verbonden | fout
        self.ssid      = None
        self.ip        = None
        self.rssi      = None
        self._slot     = threading.Lock()

    # ── Config persistentie ───────────────────────────────────────────────────

    def laad_netwerken(self):
        try:
            with open(NETWORKS_FILE) as f:
                return json.load(f)
        except Exception:
            return {"standaard": None, "bekend": {}}

    def sla_op(self, data):
        os.makedirs(CONFIG_DIR, exist_ok=True)
        tmp = NETWORKS_FILE + ".tmp"
        with open(tmp, 'w') as f:
            json.dump(data, f, indent=2, ensure_ascii=False)
        os.replace(tmp, NETWORKS_FILE)

    # ── WiFi scan ────────────────────────────────────────────────────────────

    def scan(self):
        rc, out, _ = run(f"iwlist {STA_IFACE} scan", timeout=20)
        if rc != 0:
            return []
        netwerken, huidig = [], {}
        for regel in out.split('\n'):
            r = regel.strip()
            if 'Cell' in r and 'Address' in r:
                if huidig.get('ssid'):
                    netwerken.append(huidig)
                huidig = {}
            elif r.startswith('ESSID:'):
                ssid = r[7:].strip('"')
                if ssid:
                    huidig['ssid'] = ssid
            elif 'Signal level' in r:
                try:
                    huidig['rssi'] = int(r.split('Signal level=')[1].split(' ')[0].rstrip('dBm'))
                except Exception:
                    huidig['rssi'] = -99
        if huidig.get('ssid'):
            netwerken.append(huidig)
        # Dedupliceer en sorteer op signaalsterkte
        gezien, uniek = set(), []
        for n in netwerken:
            if n['ssid'] not in gezien:
                gezien.add(n['ssid'])
                uniek.append(n)
        uniek.sort(key=lambda x: x.get('rssi', -99), reverse=True)
        return uniek

    # ── Verbinden ─────────────────────────────────────────────────────────────

    def verbind(self, ssid, wachtwoord):
        with self._slot:
            log.info(f"Verbinden met: {ssid}")
            self.staat = "verbinding_zoeken"
            self.ssid  = ssid
            # Schrijf wpa_supplicant configuratie voor STA interface
            config = (
                "ctrl_interface=DIR=/var/run/wpa_supplicant GROUP=netdev\n"
                "update_config=1\ncountry=NL\n\n"
                f'network={{\n    ssid="{ssid}"\n    psk="{wachtwoord}"\n    key_mgmt=WPA-PSK\n}}\n'
            )
            try:
                wpa_pad = f"/etc/wpa_supplicant/wpa_supplicant-{STA_IFACE}.conf"
                with open(wpa_pad, 'w') as f:
                    f.write(config)
            except Exception as e:
                log.error(f"Kan wpa_supplicant-config niet schrijven: {e}")
                self.staat = "fout"
                return False

            run(f"wpa_cli -i {STA_IFACE} reconfigure")
            time.sleep(3)
            run(f"dhclient -r {STA_IFACE}")
            run(f"dhclient {STA_IFACE}", timeout=30)
            return self._wacht_verbonden()

    def _wacht_verbonden(self):
        for _ in range(20):
            rc, out, _ = run(f"wpa_cli -i {STA_IFACE} status")
            if 'wpa_state=COMPLETED' in out:
                _, ip_out, _ = run(
                    f"ip addr show {STA_IFACE} | grep 'inet ' | awk '{{print $2}}'"
                )
                self.ip   = ip_out.split('/')[0] if ip_out else None
                self.rssi = self._lees_rssi()
                self.staat = "verbonden"
                log.info(f"Verbonden — IP: {self.ip}")
                # Herstel NAT-routing
                run("iptables-restore < /etc/iptables/rules.v4")
                return True
            time.sleep(2)
        self.staat = "fout"
        log.warning(f"Kon niet verbinden met {self.ssid}")
        return False

    def _lees_rssi(self):
        _, out, _ = run(
            f"iwconfig {STA_IFACE} 2>/dev/null | grep 'Signal level'"
        )
        try:
            return int(out.split('Signal level=')[1].split(' ')[0].rstrip('dBm'))
        except Exception:
            return None

    # ── Status ────────────────────────────────────────────────────────────────

    def haal_status_op(self):
        with self._slot:
            if self.staat == "verbonden":
                self.rssi = self._lees_rssi()
            return {
                "staat": self.staat,
                "ssid":  self.ssid,
                "ip":    self.ip,
                "rssi":  self.rssi,
            }

    # ── Ontkoppelen ───────────────────────────────────────────────────────────

    def ontkoppel(self):
        with self._slot:
            run(f"wpa_cli -i {STA_IFACE} disconnect")
            run(f"dhclient -r {STA_IFACE}")
            self.staat = "inactief"
            self.ssid  = None
            self.ip    = None
            self.rssi  = None

    # ── Auto-verbinden bij start ──────────────────────────────────────────────

    def auto_verbind(self):
        data = self.laad_netwerken()
        ssid = data.get("standaard")
        if not ssid:
            return
        ww = data.get("bekend", {}).get(ssid)
        if ww:
            log.info(f"Auto-verbinden met standaard netwerk: {ssid}")
            threading.Thread(
                target=self.verbind, args=(ssid, ww), daemon=True
            ).start()


# ── Hoofdservice ──────────────────────────────────────────────────────────────

class BKOSBridge:
    def __init__(self):
        self.netwerk  = NetwerkBeheer()
        self.uart     = None
        self._lopend  = True
        signal.signal(signal.SIGTERM, self._stop)
        signal.signal(signal.SIGINT,  self._stop)

    def _stop(self, *_):
        log.info("Stoppen...")
        self._lopend = False

    # ── UART uitvoer ──────────────────────────────────────────────────────────

    def _stuur(self, data: dict):
        if self.uart and self.uart.is_open:
            try:
                self.uart.write((json.dumps(data, ensure_ascii=False) + '\n').encode())
            except Exception as e:
                log.error(f"UART schrijffout: {e}")

    # ── Commandoverwerking ────────────────────────────────────────────────────

    def _verwerk(self, tekst: str):
        try:
            cmd = json.loads(tekst)
        except json.JSONDecodeError:
            self._stuur({"err": "ongeldige JSON"})
            return

        c = cmd.get("cmd", "")
        log.info(f"Ontvangen: {cmd}")

        if c == "status":
            self._stuur({"ok": "status", **self.netwerk.haal_status_op()})

        elif c == "scan":
            self._stuur({"ok": "scan", "staat": "bezig"})
            netwerken = self.netwerk.scan()
            self._stuur({"ok": "scan", "netwerken": netwerken})

        elif c == "verbind":
            ssid = cmd.get("ssid", "")
            ww   = cmd.get("pass", "")
            if not ssid:
                self._stuur({"err": "ssid ontbreekt"})
                return
            self._stuur({"ok": "verbinding_zoeken", "ssid": ssid})
            def _doe():
                ok = self.netwerk.verbind(ssid, ww)
                self._stuur({"ok": "verbind_klaar", "succes": ok,
                             **self.netwerk.haal_status_op()})
            threading.Thread(target=_doe, daemon=True).start()

        elif c == "stel_standaard_in":
            ssid = cmd.get("ssid", "")
            ww   = cmd.get("pass", "")
            if not ssid:
                self._stuur({"err": "ssid ontbreekt"})
                return
            data = self.netwerk.laad_netwerken()
            data["standaard"] = ssid
            data.setdefault("bekend", {})[ssid] = ww
            self.netwerk.sla_op(data)
            self._stuur({"ok": "standaard_ingesteld", "ssid": ssid})

        elif c == "vergeet":
            ssid = cmd.get("ssid", "")
            data = self.netwerk.laad_netwerken()
            data.get("bekend", {}).pop(ssid, None)
            if data.get("standaard") == ssid:
                data["standaard"] = None
            self.netwerk.sla_op(data)
            self._stuur({"ok": "vergeten", "ssid": ssid})

        elif c == "lijst_bekend":
            data = self.netwerk.laad_netwerken()
            self._stuur({
                "ok": "lijst_bekend",
                "netwerken": list(data.get("bekend", {}).keys()),
                "standaard": data.get("standaard"),
            })

        elif c == "ontkoppel":
            self.netwerk.ontkoppel()
            self._stuur({"ok": "ontkoppeld"})

        elif c == "herstart":
            self._stuur({"ok": "herstart"})
            time.sleep(1)
            run("reboot")

        else:
            self._stuur({"err": f"onbekend commando: {c}"})

    # ── UART lus ──────────────────────────────────────────────────────────────

    def _uart_lus(self):
        buf = ""
        while self._lopend:
            try:
                if self.uart and self.uart.in_waiting:
                    buf += self.uart.read(self.uart.in_waiting).decode('utf-8', errors='ignore')
                    while '\n' in buf:
                        lijn, buf = buf.split('\n', 1)
                        lijn = lijn.strip()
                        if lijn:
                            self._verwerk(lijn)
                else:
                    time.sleep(0.05)
            except Exception as e:
                log.error(f"UART leesfoout: {e}")
                time.sleep(1)

    # ── Hartslag lus ──────────────────────────────────────────────────────────

    def _hartslag_lus(self):
        while self._lopend:
            time.sleep(HARTSLAG_INTERVAL)
            self._stuur({"hartslag": True, **self.netwerk.haal_status_op()})

    # ── Start ─────────────────────────────────────────────────────────────────

    def run(self):
        log.info("BKOS-WiFi-Brug gestart")
        try:
            self.uart = serial.Serial(UART_DEV, UART_BAUD, timeout=0.1)
            log.info(f"UART: {UART_DEV} @ {UART_BAUD} baud")
        except Exception as e:
            log.error(f"UART openen mislukt: {e}")
            sys.exit(1)

        self.netwerk.auto_verbind()

        threading.Thread(target=self._uart_lus,     daemon=True).start()
        threading.Thread(target=self._hartslag_lus, daemon=True).start()

        while self._lopend:
            time.sleep(0.5)

        if self.uart:
            self.uart.close()
        log.info("BKOS-WiFi-Brug gestopt")


if __name__ == "__main__":
    BKOSBridge().run()
