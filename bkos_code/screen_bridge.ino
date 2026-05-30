// screen_bridge.ino — WiFi-bridge bedieningsscherm voor BKOS-NUI
// Onderdeel van BKOS-NUI; voeg toe aan de BKOS_NUI/ map

#include "screen_bridge.h"
#include "hw_bridge.h"
#include "app_state.h"
#include "ui_colors.h"
#include "ui_draw.h"
#include "nav_bar.h"

// ── Lay-out constanten ────────────────────────────────────────────────────────
#define BR_MARGE      10
#define BR_STATUS_Y   10
#define BR_STATUS_H   60
#define BR_BTN_Y     (BR_STATUS_Y + BR_STATUS_H + 8)
#define BR_BTN_H      44
#define BR_BTN_W     120
#define BR_LIJST_Y   (BR_BTN_Y + BR_BTN_H + 8)
#define BR_RIJ_H      44
#define BR_LIJST_MAX   8   // zichtbare rijen

// Knoppen (X-posities)
#define BR_BTN_SCAN_X     BR_MARGE
#define BR_BTN_AAN_X     (BR_MARGE + BR_BTN_W + 8)
#define BR_BTN_UIT_X     (BR_MARGE + 2*(BR_BTN_W + 8))
#define BR_BTN_ONTKOP_X  (BR_MARGE + 3*(BR_BTN_W + 8))

static int  _scrof = 0;         // scroll-offset in scanlijst
static int  _geselecteerd = -1; // geselecteerd netwerk (-1 = geen)
static bool _toon_verbind = false; // toont "Verbind"-actieknop

// ── Hulpfuncties ──────────────────────────────────────────────────────────────

static uint16_t _staat_kleur(BridgeStaat s) {
    switch (s) {
        case BRIDGE_VERBONDEN:          return KLEUR_GROEN;
        case BRIDGE_VERBINDING_ZOEKEN:  return KLEUR_GEEL;
        case BRIDGE_OPSTARTTEN:         return KLEUR_GEEL;
        case BRIDGE_FOUT:               return KLEUR_ROOD;
        default:                        return KLEUR_GRIJS;
    }
}

static const char* _staat_tekst(BridgeStaat s) {
    switch (s) {
        case BRIDGE_UIT:                return "UIT";
        case BRIDGE_OPSTARTTEN:         return "Pi start op...";
        case BRIDGE_INACTIEF:           return "Inactief";
        case BRIDGE_VERBINDING_ZOEKEN:  return "Verbinding zoeken...";
        case BRIDGE_VERBONDEN:          return "Verbonden";
        case BRIDGE_FOUT:               return "Fout";
        default:                        return "?";
    }
}

// ── Statusbalk tekenen ────────────────────────────────────────────────────────
static void _teken_status() {
    gfx->fillRect(BR_MARGE, BR_STATUS_Y, 800 - 2*BR_MARGE, BR_STATUS_H, KLEUR_VLAK);
    ui_kader(BR_MARGE, BR_STATUS_Y, 800 - 2*BR_MARGE, BR_STATUS_H, _staat_kleur(bridge_status.staat));

    gfx->setTextColor(_staat_kleur(bridge_status.staat));
    gfx->setTextSize(2);
    gfx->setCursor(BR_MARGE + 10, BR_STATUS_Y + 8);
    gfx->print("WiFi-Bridge: ");
    gfx->print(_staat_tekst(bridge_status.staat));

    if (bridge_status.staat == BRIDGE_VERBONDEN) {
        gfx->setTextSize(1);
        gfx->setTextColor(KLEUR_TEKST);
        gfx->setCursor(BR_MARGE + 10, BR_STATUS_Y + 36);
        gfx->print(bridge_status.ssid);
        gfx->print("  IP: ");
        gfx->print(bridge_status.ip);
        if (bridge_status.rssi) {
            gfx->print("  RSSI: ");
            gfx->print(bridge_status.rssi);
            gfx->print("dBm");
        }
    }
}

// ── Actieknoppen tekenen ──────────────────────────────────────────────────────
static void _teken_knoppen() {
    bool pi_aan = (bridge_status.staat != BRIDGE_UIT);
    bool scan_ok = (bridge_status.staat == BRIDGE_INACTIEF ||
                    bridge_status.staat == BRIDGE_VERBONDEN);

    ui_knop(BR_BTN_SCAN_X, BR_BTN_Y, BR_BTN_W, BR_BTN_H,
            bridge_status.scan_bezig ? "Scannen..." : "Scan",
            scan_ok && !bridge_status.scan_bezig ? KLEUR_KNOP : KLEUR_GRIJS);

    ui_knop(BR_BTN_AAN_X, BR_BTN_Y, BR_BTN_W, BR_BTN_H,
            "Pi Aan",
            !pi_aan ? KLEUR_GROEN : KLEUR_GRIJS);

    ui_knop(BR_BTN_UIT_X, BR_BTN_Y, BR_BTN_W, BR_BTN_H,
            "Pi Uit",
            pi_aan ? KLEUR_ROOD : KLEUR_GRIJS);

    if (bridge_status.staat == BRIDGE_VERBONDEN) {
        ui_knop(BR_BTN_ONTKOP_X, BR_BTN_Y, BR_BTN_W, BR_BTN_H,
                "Ontkoppel", KLEUR_ORANJE);
    }

    // "Verbind"-knop als netwerk geselecteerd is
    if (_geselecteerd >= 0 && _geselecteerd < bridge_status.scan_count) {
        ui_knop(800 - BR_MARGE - BR_BTN_W, BR_BTN_Y, BR_BTN_W, BR_BTN_H,
                "Verbind", KLEUR_BLAUW);
    }
}

// ── Scanlijst tekenen ─────────────────────────────────────────────────────────
static void _teken_lijst() {
    int nav_h  = nav_bar_hoogte();
    int lijst_h = 480 - nav_h - BR_LIJST_Y - BR_MARGE;
    int max_rijen = lijst_h / BR_RIJ_H;

    // Achtergrond
    gfx->fillRect(BR_MARGE, BR_LIJST_Y, 800 - 2*BR_MARGE, lijst_h, KLEUR_ACHTERGROND);

    if (bridge_status.scan_count == 0) {
        gfx->setTextColor(KLEUR_GRIJS);
        gfx->setTextSize(1);
        gfx->setCursor(BR_MARGE + 10, BR_LIJST_Y + 16);
        gfx->print("Geen netwerken. Druk op 'Scan' om te zoeken.");
        return;
    }

    // Kolomkoppen
    gfx->setTextColor(KLEUR_HEADER);
    gfx->setTextSize(1);
    gfx->setCursor(BR_MARGE + 10, BR_LIJST_Y + 4);
    gfx->print("Netwerk (SSID)");
    gfx->setCursor(700, BR_LIJST_Y + 4);
    gfx->print("Signaal");

    for (int i = 0; i < max_rijen; i++) {
        int idx = i + _scrof;
        if (idx >= bridge_status.scan_count) break;

        int ry = BR_LIJST_Y + 20 + i * BR_RIJ_H;
        bool geselecteerd = (idx == _geselecteerd);

        uint16_t bg = geselecteerd ? KLEUR_SELECTIE : (i % 2 ? KLEUR_VLAK : KLEUR_ACHTERGROND);
        gfx->fillRect(BR_MARGE, ry, 800 - 2*BR_MARGE, BR_RIJ_H - 2, bg);

        gfx->setTextColor(geselecteerd ? KLEUR_WIT : KLEUR_TEKST);
        gfx->setTextSize(1);
        gfx->setCursor(BR_MARGE + 10, ry + 14);
        gfx->print(bridge_status.scan_netwerken[idx].ssid);

        // Signaalsterkte als blokjes
        int8_t rssi = bridge_status.scan_netwerken[idx].rssi;
        uint16_t sig_kleur = rssi > -60 ? KLEUR_GROEN : (rssi > -75 ? KLEUR_GEEL : KLEUR_ROOD);
        int blokjes = rssi > -60 ? 4 : (rssi > -75 ? 3 : (rssi > -85 ? 2 : 1));
        for (int b = 0; b < 4; b++) {
            uint16_t k = b < blokjes ? sig_kleur : KLEUR_GRIJS;
            int bx = 700 + b * 18;
            int bh = 8 + b * 6;
            gfx->fillRect(bx, ry + BR_RIJ_H - 4 - bh, 12, bh, k);
        }

        // Scheidingslijn
        gfx->drawFastHLine(BR_MARGE, ry + BR_RIJ_H - 2, 800 - 2*BR_MARGE, KLEUR_LIJN);
    }

    // Scroll-indicatoren
    if (_scrof > 0) {
        gfx->setTextColor(KLEUR_TEKST); gfx->setTextSize(1);
        gfx->setCursor(780, BR_LIJST_Y + 22);
        gfx->print("^");
    }
    if (_scrof + max_rijen < bridge_status.scan_count) {
        gfx->setCursor(780, BR_LIJST_Y + lijst_h - 20);
        gfx->print("v");
    }
}

// ── Volledig hertekenen ───────────────────────────────────────────────────────
void screen_bridge_teken() {
    gfx->fillScreen(KLEUR_ACHTERGROND);
    _teken_status();
    _teken_knoppen();
    _teken_lijst();
    nav_bar_teken();
}

// ── Touch verwerking ──────────────────────────────────────────────────────────
void screen_bridge_run(int x, int y, bool aanraking) {
    static uint32_t _vorige_tekst_ts = 0;

    // Periodiek status bijwerken
    if (millis() - _vorige_tekst_ts > 2000) {
        _vorige_tekst_ts = millis();
        _teken_status();
        _teken_knoppen();
    }

    if (!aanraking) return;

    // Nav bar
    if (nav_bar_touch(x, y)) {
        herteken = true;
        return;
    }

    // ── Actieknoppen ─────────────────────────────────────────────────────────
    // Scan
    if (y >= BR_BTN_Y && y < BR_BTN_Y + BR_BTN_H) {
        bool pi_aan  = (bridge_status.staat != BRIDGE_UIT);
        bool scan_ok = (bridge_status.staat == BRIDGE_INACTIEF ||
                        bridge_status.staat == BRIDGE_VERBONDEN);

        if (x >= BR_BTN_SCAN_X && x < BR_BTN_SCAN_X + BR_BTN_W && scan_ok) {
            _geselecteerd = -1;
            bridge_scan();
            _teken_knoppen();
            return;
        }
        // Pi Aan
        if (x >= BR_BTN_AAN_X && x < BR_BTN_AAN_X + BR_BTN_W && !pi_aan) {
            bridge_zet_aan();
            herteken = true;
            return;
        }
        // Pi Uit
        if (x >= BR_BTN_UIT_X && x < BR_BTN_UIT_X + BR_BTN_W && pi_aan) {
            bridge_zet_uit();
            herteken = true;
            return;
        }
        // Ontkoppel
        if (x >= BR_BTN_ONTKOP_X && x < BR_BTN_ONTKOP_X + BR_BTN_W &&
            bridge_status.staat == BRIDGE_VERBONDEN) {
            bridge_ontkoppel();
            _teken_status();
            _teken_knoppen();
            return;
        }
        // Verbind (geselecteerd netwerk)
        int verbind_x = 800 - BR_MARGE - BR_BTN_W;
        if (x >= verbind_x && _geselecteerd >= 0 &&
            _geselecteerd < bridge_status.scan_count) {
            // Wachtwoord invoer via bestaand toetsenbord is complex;
            // voorlopig stuur verbinding zonder wachtwoord (open netwerken)
            // of gebruik opgeslagen wachtwoord als het netwerk al bekend is.
            // TODO: koppel aan ui_toetsenbord voor wachtwoordinvoer
            bridge_verbind(bridge_status.scan_netwerken[_geselecteerd].ssid, "");
            herteken = true;
            return;
        }
    }

    // ── Scanlijst touch ───────────────────────────────────────────────────────
    int nav_h  = nav_bar_hoogte();
    int lijst_h = 480 - nav_h - BR_LIJST_Y - BR_MARGE;
    int max_rijen = lijst_h / BR_RIJ_H;

    if (y >= BR_LIJST_Y + 20 && y < BR_LIJST_Y + lijst_h) {
        int rij_in_scherm = (y - BR_LIJST_Y - 20) / BR_RIJ_H;
        int idx = rij_in_scherm + _scrof;

        // Scroll via rechterrand
        if (x > 770) {
            if (y < BR_LIJST_Y + lijst_h / 2 && _scrof > 0) {
                _scrof--;
                _teken_lijst();
            } else if (y >= BR_LIJST_Y + lijst_h / 2 &&
                       _scrof + max_rijen < bridge_status.scan_count) {
                _scrof++;
                _teken_lijst();
            }
            return;
        }

        if (idx >= 0 && idx < bridge_status.scan_count) {
            _geselecteerd = (_geselecteerd == idx) ? -1 : idx;
            _teken_lijst();
            _teken_knoppen();
        }
    }
}
