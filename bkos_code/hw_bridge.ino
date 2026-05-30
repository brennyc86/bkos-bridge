// hw_bridge.ino — UART-communicatie met BKOS-WiFi-Brug Pi module
// Onderdeel van BKOS-NUI; voeg toe aan de BKOS_NUI/ map

#include "hw_bridge.h"
#include "app_state.h"
#include "io.h"

// JSON-parser: minimale implementatie zonder externe bibliotheek
// Haalt waarde op voor een gegeven sleutel uit platte JSON-string
static bool json_haal_string(const char* json, const char* sleutel,
                              char* buf, size_t buf_len) {
    char zoek[48];
    snprintf(zoek, sizeof(zoek), "\"%s\":\"", sleutel);
    const char* p = strstr(json, zoek);
    if (!p) return false;
    p += strlen(zoek);
    const char* einde = strchr(p, '"');
    if (!einde) return false;
    size_t len = min((size_t)(einde - p), buf_len - 1);
    memcpy(buf, p, len);
    buf[len] = '\0';
    return true;
}

static bool json_haal_int(const char* json, const char* sleutel, int* waarde) {
    char zoek[48];
    snprintf(zoek, sizeof(zoek), "\"%s\":", sleutel);
    const char* p = strstr(json, zoek);
    if (!p) return false;
    p += strlen(zoek);
    *waarde = atoi(p);
    return true;
}

static bool json_heeft_waarde(const char* json, const char* sleutel, const char* waarde) {
    char zoek[64];
    snprintf(zoek, sizeof(zoek), "\"%s\":\"%s\"", sleutel, waarde);
    return strstr(json, zoek) != nullptr;
}

// ── Globals ───────────────────────────────────────────────────────────────────
BridgeStatus bridge_status;
static HardwareSerial BridgeSerial(1);  // UART1
static char _rx_buf[512];
static int  _rx_pos = 0;
static uint32_t _opstart_ts = 0;

// ── Init ──────────────────────────────────────────────────────────────────────
void bridge_init() {
    memset(&bridge_status, 0, sizeof(bridge_status));
    bridge_status.staat = BRIDGE_UIT;
    BridgeSerial.begin(BRIDGE_UART_BAUD, SERIAL_8N1, BRIDGE_UART_RX, BRIDGE_UART_TX);
}

// ── Stuur commando naar Pi ────────────────────────────────────────────────────
static void _stuur(const char* json) {
    BridgeSerial.println(json);
}

// ── Verwerk ontvangen regel ───────────────────────────────────────────────────
static void _verwerk_regel(const char* lijn) {
    // Bepaal sleutel "ok", "err" of "hartslag"
    bool is_hartslag = (strstr(lijn, "\"hartslag\":true") != nullptr);
    bool is_ok       = (strstr(lijn, "\"ok\":") != nullptr);

    if (is_hartslag || is_ok) {
        bridge_status.laatste_hartslag = millis();

        // Lees staat
        char staat[32] = "";
        json_haal_string(lijn, "staat", staat, sizeof(staat));

        if (strcmp(staat, "verbonden") == 0) {
            bridge_status.staat = BRIDGE_VERBONDEN;
        } else if (strcmp(staat, "verbinding_zoeken") == 0) {
            bridge_status.staat = BRIDGE_VERBINDING_ZOEKEN;
        } else if (strcmp(staat, "inactief") == 0) {
            bridge_status.staat = BRIDGE_INACTIEF;
        } else if (strcmp(staat, "fout") == 0) {
            bridge_status.staat = BRIDGE_FOUT;
        } else if (bridge_status.staat == BRIDGE_OPSTARTTEN &&
                   (is_hartslag || is_ok)) {
            // Eerste bericht na opstart = Pi klaar
            bridge_status.staat = BRIDGE_INACTIEF;
        }

        // Lees SSID, IP, RSSI
        json_haal_string(lijn, "ssid", bridge_status.ssid, BRIDGE_SSID_LEN);
        json_haal_string(lijn, "ip",   bridge_status.ip,   BRIDGE_IP_LEN);
        int rssi_val = 0;
        if (json_haal_int(lijn, "rssi", &rssi_val))
            bridge_status.rssi = (int8_t)rssi_val;
    }

    // Scan resultaat
    if (json_heeft_waarde(lijn, "ok", "scan")) {
        bridge_status.scan_bezig = false;
        bridge_status.scan_count = 0;
        const char* netwerken = strstr(lijn, "\"netwerken\":[");
        if (netwerken) {
            netwerken += 13;  // sla "netwerken":[ over
            const char* p = netwerken;
            while (*p && *p != ']' && bridge_status.scan_count < BRIDGE_MAX_SCAN) {
                // Zoek {"ssid":"...","rssi":...}
                const char* ssid_start = strstr(p, "\"ssid\":\"");
                if (!ssid_start || ssid_start >= strchr(p, ']')) break;
                ssid_start += 8;
                const char* ssid_einde = strchr(ssid_start, '"');
                if (!ssid_einde) break;

                BridgeNetwerk& n = bridge_status.scan_netwerken[bridge_status.scan_count];
                size_t len = min((size_t)(ssid_einde - ssid_start), (size_t)(BRIDGE_SSID_LEN - 1));
                memcpy(n.ssid, ssid_start, len);
                n.ssid[len] = '\0';

                const char* rssi_p = strstr(ssid_einde, "\"rssi\":");
                n.rssi = rssi_p ? (int8_t)atoi(rssi_p + 7) : -99;
                bridge_status.scan_count++;
                p = ssid_einde + 1;
            }
        }
    }

    // Verbind klaar
    if (json_heeft_waarde(lijn, "ok", "verbind_klaar")) {
        int succes = 0;
        json_haal_int(lijn, "succes", &succes);
        if (!succes) bridge_status.staat = BRIDGE_FOUT;
    }
}

// ── Verwerk loop (aanroepen in hw_loop) ───────────────────────────────────────
void bridge_verwerk() {
    // Lees beschikbare bytes
    while (BridgeSerial.available()) {
        char c = BridgeSerial.read();
        if (c == '\n' || c == '\r') {
            if (_rx_pos > 0) {
                _rx_buf[_rx_pos] = '\0';
                _verwerk_regel(_rx_buf);
                _rx_pos = 0;
            }
        } else if (_rx_pos < (int)sizeof(_rx_buf) - 1) {
            _rx_buf[_rx_pos++] = c;
        }
    }

    // Opstart time-out bewaking
    if (bridge_status.staat == BRIDGE_OPSTARTTEN) {
        if (millis() - _opstart_ts > BRIDGE_BOOT_MS) {
            bridge_status.staat = BRIDGE_FOUT;  // Pi reageert niet
        }
    }

    // Hartslag time-out (alleen als Pi zou moeten draaien)
    if (bridge_status.staat == BRIDGE_VERBONDEN ||
        bridge_status.staat == BRIDGE_INACTIEF) {
        if (bridge_status.laatste_hartslag > 0 &&
            millis() - bridge_status.laatste_hartslag > BRIDGE_HARTSLAG_MS) {
            bridge_status.staat = BRIDGE_FOUT;
        }
    }
}

// ── Publieke commando's ───────────────────────────────────────────────────────
void bridge_stuur_status_verzoek() {
    _stuur("{\"cmd\":\"status\"}");
}

void bridge_scan() {
    bridge_status.scan_bezig = true;
    bridge_status.scan_count = 0;
    _stuur("{\"cmd\":\"scan\"}");
}

void bridge_verbind(const char* ssid, const char* wachtwoord) {
    char buf[160];
    snprintf(buf, sizeof(buf),
             "{\"cmd\":\"verbind\",\"ssid\":\"%s\",\"pass\":\"%s\"}", ssid, wachtwoord);
    _stuur(buf);
    bridge_status.staat = BRIDGE_VERBINDING_ZOEKEN;
}

void bridge_stel_standaard_in(const char* ssid, const char* wachtwoord) {
    char buf[160];
    snprintf(buf, sizeof(buf),
             "{\"cmd\":\"stel_standaard_in\",\"ssid\":\"%s\",\"pass\":\"%s\"}", ssid, wachtwoord);
    _stuur(buf);
}

void bridge_lijst_bekend() {
    _stuur("{\"cmd\":\"lijst_bekend\"}");
}

void bridge_ontkoppel() {
    _stuur("{\"cmd\":\"ontkoppel\"}");
    bridge_status.staat = BRIDGE_INACTIEF;
    bridge_status.ssid[0] = '\0';
    bridge_status.ip[0]   = '\0';
}

void bridge_herstart_pi() {
    _stuur("{\"cmd\":\"herstart\"}");
    bridge_status.staat            = BRIDGE_OPSTARTTEN;
    bridge_status.laatste_hartslag = 0;
    _opstart_ts = millis();
}

void bridge_zet_aan() {
#if BRIDGE_IO_VOEDING < 255
    io_apparaat_toggle(BRIDGE_IO_VOEDING, true);
#endif
    bridge_status.staat = BRIDGE_OPSTARTTEN;
    _opstart_ts = millis();
    bridge_status.laatste_hartslag = 0;
}

void bridge_zet_uit() {
#if BRIDGE_IO_VOEDING < 255
    io_apparaat_toggle(BRIDGE_IO_VOEDING, false);
#endif
    bridge_status.staat = BRIDGE_UIT;
    bridge_status.ssid[0] = '\0';
    bridge_status.ip[0]   = '\0';
}
