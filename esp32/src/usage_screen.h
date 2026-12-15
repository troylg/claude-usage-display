#pragma once

#include "oled.h"

enum class UsageView : uint8_t {
  MAIN,   // First two windows as big bars
  SPEND,  // Paid extra usage: spent this month, cap, remaining (same status row as MAIN)
  APPS,   // Week by app: this week's usage by app
  EXTRA,  // Details: paid extra usage, model-specific limits, server reply, WiFi
  CONNECTIONS,  // WiFi / IP / Claude, each with its state (like the startup screen)
  QR,     // QR code for the web page
  HELP_BUTTONS,  // How to use the button
  HELP_SYMBOLS,  // What the screen's symbols mean
  SETUP,  // Setup WiFi name/password/address (small button hold)
};

// Network details for the screen (copied, so drawing never touches live settings).
struct NetInfo {
  bool staConnected;
  bool staConfigured;
  bool apActive;
  bool webLoginIsDefault;   // Still admin + the setup AP password
  bool tzSet;               // Time zone configured -> show reset clock times
  bool clock24;
  char staIp[16];
  char apIp[16];
  char apSsid[33];
  char apPass[65];
  char host[33];
  bool pairActive;          // A browser is waiting for button sign-in
  char pairCode[8];
  uint32_t pairSecsLeft;
  int8_t   rssi;            // dBm while connected, else 0
  uint8_t  dropReason;      // Last WiFi drop since boot (0 = none)
  uint32_t dropAgoS;
  char     staSsid[33];     // Saved home network name
  uint16_t staFails;        // Failed join tries since the last connect
  uint8_t  staFailReason;   // Why the last try failed (0 = none)
};

/**
 * Draws the whole usage screen and sends it to the panel.
 * @param flashMsg  Optional transient message (e.g. "Refreshing...") or NULL.
 */
void drawUsageScreen(Canvas* comp, UsageView view, const char* flashMsg, const NetInfo& net);
