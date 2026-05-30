#pragma once

// ── Hardware pinnen UART1 → Pi Zero ──────────────────────────────────────────
// Kruisverbinding: ESP32 RX ← Pi GPIO14(TX), ESP32 TX → Pi GPIO15(RX)
// Pas aan naar vrije pins op jouw board
#define BRIDGE_UART_RX   4    // GPIO4  = ESP32 RX ← Pi TX
#define BRIDGE_UART_TX   5    // GPIO5  = ESP32 TX → Pi RX
#define BRIDGE_UART_BAUD 9600

// IO-kanaal dat de voeding van de Pi schakelt (stel 255 in om dit uit te schakelen)
// Stel in op het BKOS IO-kanaalnummer dat de Pi-voeding regelt
#define BRIDGE_IO_VOEDING 255  // 255 = niet gebruikt

// Timeouts
#define BRIDGE_BOOT_MS       60000UL  // max wachttijd Pi opstart
#define BRIDGE_HARTSLAG_MS   15000UL  // time-out als hartslag wegblijft
#define BRIDGE_CMD_TIMEOUT   5000UL   // wachttijd op antwoord na commando

// Maximale lengtes
#define BRIDGE_SSID_LEN  33
#define BRIDGE_PASS_LEN  65
#define BRIDGE_IP_LEN    16
#define BRIDGE_MAX_SCAN  10   // max netwerken in scanlijst

// ── Status enum ──────────────────────────────────────────────────────────────
enum BridgeStaat : uint8_t {
    BRIDGE_UIT,              // voeding uit
    BRIDGE_OPSTARTTEN,       // Pi aan het opstarten
    BRIDGE_INACTIEF,         // klaar maar niet verbonden
    BRIDGE_VERBINDING_ZOEKEN,
    BRIDGE_VERBONDEN,
    BRIDGE_FOUT
};

// ── Gescand netwerk ───────────────────────────────────────────────────────────
struct BridgeNetwerk {
    char  ssid[BRIDGE_SSID_LEN];
    int8_t rssi;
};

// ── Bridge status (globaal) ───────────────────────────────────────────────────
struct BridgeStatus {
    BridgeStaat staat;
    char ssid[BRIDGE_SSID_LEN];
    char ip[BRIDGE_IP_LEN];
    int8_t rssi;
    uint32_t laatste_hartslag;
    bool scan_bezig;
    uint8_t  scan_count;
    BridgeNetwerk scan_netwerken[BRIDGE_MAX_SCAN];
};

extern BridgeStatus bridge_status;

// ── API ───────────────────────────────────────────────────────────────────────
void bridge_init();
void bridge_verwerk();                                        // aanroepen in hw_loop()
void bridge_stuur_status_verzoek();
void bridge_scan();
void bridge_verbind(const char* ssid, const char* wachtwoord);
void bridge_stel_standaard_in(const char* ssid, const char* wachtwoord);
void bridge_lijst_bekend();
void bridge_ontkoppel();
void bridge_herstart_pi();
void bridge_zet_aan();   // via IO-kanaal
void bridge_zet_uit();   // via IO-kanaal
