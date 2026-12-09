#pragma once
#include <Arduino.h>

/**
 * Sign in by pressing the device's button (no password to remember).
 *
 *  1. Browser: POST /api/pair-start  -> { id, code }      (public)
 *  2. OLED shows the same 4-digit code: big button = allow, small = deny.
 *  3. Browser polls GET /api/pair-poll?id=...  -> { state, token }
 *  4. The token is a long-lived browser key: "Authorization: Bearer <token>".
 *
 * Keys are kept in NVS (task_prefs namespace, so factory reset clears them).
 * Up to PAIR_MAX_SESSIONS browsers; the oldest is dropped when full.
 */
#define PAIR_MAX_SESSIONS 8
#define PAIR_TIMEOUT_MS   60000UL

enum class PairState : uint8_t { NONE, PENDING, APPROVED, DENIED, EXPIRED };

void      pairBegin();                                   // Load stored browser keys
bool      pairCheckToken(const String& authHeader);      // "Bearer <token>" valid?
bool      pairStart(String& id, String& code, String& err);
PairState pairPoll(const String& id, String& token);     // token set once, on APPROVED
const char* pairStateText(PairState st);

// Device side (main loop / screen)
bool      pairPending(char* code, size_t len, uint32_t* secsLeft);
void      pairButton(bool approve);

uint8_t   pairSessionCount();
void      pairClearSessions();
