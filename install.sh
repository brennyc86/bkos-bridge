#!/bin/bash
# BKOS-WiFi-Brug installatiescript
# Uitvoeren als root op Raspberry Pi OS Lite (64-bit aanbevolen)
# Vereist: Pi Zero 2 W + USB WiFi dongle (wlan1)

set -e
BKOS_DIR="/opt/bkos-wifi-brug"
CFG_DIR="/etc/bkos-wifi-brug"
REPO_DIR="$(cd "$(dirname "$0")" && pwd)"

# ── Kleurcodes ────────────────────────────────────────────────────────────────
RED='\033[0;31m'; GRN='\033[0;32m'; YEL='\033[1;33m'; NC='\033[0m'

info()    { echo -e "${GRN}[✓]${NC} $1"; }
waarsch() { echo -e "${YEL}[!]${NC} $1"; }
fout()    { echo -e "${RED}[✗]${NC} $1"; exit 1; }

# ── Root check ────────────────────────────────────────────────────────────────
[[ $EUID -ne 0 ]] && fout "Voer dit script uit als root: sudo bash install.sh"

echo ""
echo "╔══════════════════════════════════════════╗"
echo "║       BKOS-WiFi-Brug Installatie            ║"
echo "╚══════════════════════════════════════════╝"
echo ""

# ── Interface check ───────────────────────────────────────────────────────────
if ! ip link show wlan1 &>/dev/null; then
    waarsch "wlan1 niet gevonden! Zorg dat de USB WiFi-dongle aangesloten is."
    waarsch "Koppel de dongle aan en druk op Enter om opnieuw te proberen..."
    read -r
    ip link show wlan1 &>/dev/null || fout "wlan1 nog steeds niet gevonden. Script gestopt."
fi
info "wlan1 gevonden"

# ── Gebruikersinput ───────────────────────────────────────────────────────────
echo ""
echo "── AP-instellingen (eigen WiFi-netwerk op de boot) ──"
read -rp "  AP netwerknaam (SSID)      [BKOS-Internet]: " AP_SSID
AP_SSID="${AP_SSID:-BKOS-Internet}"
read -rsp "  AP wachtwoord              [min 8 tekens]: " AP_PASS
echo ""
[[ ${#AP_PASS} -lt 8 ]] && fout "Wachtwoord moet minimaal 8 tekens zijn."

echo ""
echo "── Standaard extern netwerk (optioneel, bijv. thuisnetwerk) ──"
read -rp "  SSID extern netwerk       [leeg = overslaan]: " STD_SSID
if [[ -n "$STD_SSID" ]]; then
    read -rsp "  Wachtwoord extern netwerk: " STD_PASS
    echo ""
fi
echo ""

# ── Pakketten installeren ─────────────────────────────────────────────────────
info "Pakketten installeren..."
apt-get update -qq
apt-get install -y hostapd dnsmasq python3-serial iptables-persistent \
    wireless-tools iw wpasupplicant dhcpcd5 2>&1 | grep -E "^(Setting|Unpacking|Get:|E:)" || true

# ── UART inschakelen ──────────────────────────────────────────────────────────
info "UART inschakelen op GPIO14/15..."
# Schakel seriële console uit, hou UART hardware aan
raspi-config nonint do_serial_hw 0   2>/dev/null || true
raspi-config nonint do_serial_cons 1 2>/dev/null || true
# Zorg dat enable_uart=1 in config.txt staat
grep -qxF "enable_uart=1" /boot/config.txt || echo "enable_uart=1" >> /boot/config.txt
# Verwijder serial0 console uit cmdline als aanwezig
sed -i 's/console=serial0,[0-9]* //g' /boot/cmdline.txt 2>/dev/null || true

# ── Statisch IP voor AP-interface ─────────────────────────────────────────────
info "Statisch IP instellen voor wlan1 (AP)..."
DHCPCD="/etc/dhcpcd.conf"
if ! grep -q "interface wlan1" "$DHCPCD"; then
    cat >> "$DHCPCD" << 'EOF'

# BKOS-WiFi-Brug: statisch IP voor AP-interface
interface wlan1
    static ip_address=192.168.4.1/24
    nohook wpa_supplicant
EOF
fi

# ── hostapd configureren ──────────────────────────────────────────────────────
info "hostapd configureren..."
mkdir -p /etc/hostapd
cp "$REPO_DIR/config/hostapd.conf" /etc/hostapd/hostapd.conf
sed -i "s/^ssid=.*/ssid=$AP_SSID/" /etc/hostapd/hostapd.conf
sed -i "s/^wpa_passphrase=.*/wpa_passphrase=$AP_PASS/" /etc/hostapd/hostapd.conf
# Vertel hostapd waar de config staat
sed -i 's|^#DAEMON_CONF=.*|DAEMON_CONF="/etc/hostapd/hostapd.conf"|' /etc/default/hostapd
grep -qxF 'DAEMON_CONF="/etc/hostapd/hostapd.conf"' /etc/default/hostapd || \
    echo 'DAEMON_CONF="/etc/hostapd/hostapd.conf"' >> /etc/default/hostapd
systemctl unmask hostapd

# ── dnsmasq configureren ──────────────────────────────────────────────────────
info "dnsmasq configureren..."
cp "$REPO_DIR/config/dnsmasq.conf" /etc/dnsmasq.d/bkos-wifi-brug.conf
# Schakel default dnsmasq config uit zodat hij niet op wlan0 luistert
echo "except-interface=wlan0" >> /etc/dnsmasq.d/bkos-wifi-brug.conf || true

# ── IP-forwarding en NAT ──────────────────────────────────────────────────────
info "IP-forwarding en NAT instellen..."
sed -i 's/#net.ipv4.ip_forward=1/net.ipv4.ip_forward=1/' /etc/sysctl.conf
sysctl -w net.ipv4.ip_forward=1 &>/dev/null

iptables -t nat -F
iptables -F FORWARD
iptables -t nat -A POSTROUTING -o wlan0 -j MASQUERADE
iptables -A FORWARD -i wlan0 -o wlan1 -m state --state RELATED,ESTABLISHED -j ACCEPT
iptables -A FORWARD -i wlan1 -o wlan0 -j ACCEPT
# Sla op zodat ze bij herstart hersteld worden
iptables-save > /etc/iptables/rules.v4

# ── Service installeren ───────────────────────────────────────────────────────
info "BKOS-WiFi-Brug service installeren..."
mkdir -p "$BKOS_DIR"
cp "$REPO_DIR/service/bkos_wifi_brug.py" "$BKOS_DIR/"
chmod +x "$BKOS_DIR/bkos_wifi_brug.py"
cp "$REPO_DIR/service/bkos-wifi-brug.service" /etc/systemd/system/

# ── Netwerken config aanmaken ─────────────────────────────────────────────────
mkdir -p "$CFG_DIR"
if [[ -n "$STD_SSID" ]]; then
    cat > "$CFG_DIR/networks.json" << EOF
{
  "standaard": "$STD_SSID",
  "bekend": {
    "$STD_SSID": "$STD_PASS"
  }
}
EOF
    info "Standaard netwerk opgeslagen: $STD_SSID"
else
    cp "$REPO_DIR/config/networks.json.template" "$CFG_DIR/networks.json"
fi

# ── Services inschakelen ──────────────────────────────────────────────────────
info "Services inschakelen..."
systemctl daemon-reload
systemctl enable hostapd dnsmasq bkos-wifi-brug

# ── Klaar ─────────────────────────────────────────────────────────────────────
echo ""
echo "╔══════════════════════════════════════════╗"
echo "║  Installatie voltooid!                   ║"
echo "╚══════════════════════════════════════════╝"
echo ""
info "AP-netwerk:    $AP_SSID"
info "AP-adres:      192.168.4.1"
info "UART:          /dev/serial0 @ 9600 baud"
[[ -n "$STD_SSID" ]] && info "Standaard ext: $STD_SSID"
echo ""
waarsch "Herstart de Pi om alles te activeren: sudo reboot"
echo ""
