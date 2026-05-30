#pragma once

// ── screen_bridge — WiFi-bridge scherm voor BKOS-NUI ─────────────────────────
// Voeg SCHERM_BRIDGE toe aan de SchermID enum in app_state.h
// Voeg "Bridge" knop toe in nav_bar.ino

void screen_bridge_teken();
void screen_bridge_run(int x, int y, bool aanraking);
