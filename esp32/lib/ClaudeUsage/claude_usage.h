/**
 * claude_usage - reads Claude plan usage (5-hour / weekly windows) straight
 * from Anthropic's OAuth usage endpoint, on its own FreeRTOS task.
 *
 *   claude::begin();                    // once, after WiFi setup has started
 *   claude::Snapshot s = claude::get(); // any time, from any task (copy)
 *
 * All settings: include/claude_config.h. Login: done from the web app, token kept in NVS.
 */
#pragma once

#include <Arduino.h>
#include <claude_config.h>

namespace claude {

  enum FetchStep : uint8_t { STEP_NONE, STEP_SIGNING_IN, STEP_GETTING_USAGE };

  enum class Status : uint8_t {
    STARTING,       // Nothing fetched yet
    NO_TOKEN,       // Not logged in - log in from the web app
    NO_WIFI,        // Waiting for WiFi station connection
    OK,             // Last fetch succeeded
    AUTH_FAILED,    // Login rejected - log in again from the web app
    RATE_LIMITED,   // 429 / 403 - backing off
    NET_ERROR,      // Couldn't connect / TLS failed / timeout
    HTTP_ERROR,     // Unexpected HTTP status
    PARSE_ERROR,    // Response wasn't the JSON we expected
    API_CHANGED,    // Endpoint gone or the response shape changed - firmware needs an update
  };

  struct Window {
    const char* key;          // JSON key, e.g. "five_hour"
    const char* label;        // Short label, e.g. "5h"
    bool        present;      // Seen (non-null) in last successful response
    float       pct;          // 0-100
    uint32_t    resetEpoch;   // Unix seconds; 0 if unknown
    uint32_t    lengthS;      // Window length (from CLAUDE_WINDOW_LIST)
    float       pctPrecise;   // One-decimal percent if the API gave it, else 0
  };

  // Paid extra usage (the response's "extra_usage"). Money in currency units (e.g. dollars).
  struct Extra {
    bool  known;          // extra_usage was in the last response
    bool  enabled;
    bool  limitReached;   // Monthly spend cap hit
    float used;           // Spent this month; -1 if not given
    float limit;          // Monthly cap; -1 if none / not given
    float pct;            // 0-100; -1 if not given
    char  currency[4];    // "USD", or "" if not given
    char  offReason[24];  // Why it's off, e.g. "out_of_credits"; "" if none
  };

  // Weekly usage by app ("seven_day_breakdown"): Claude Code, Chats, Cowork, ...
  #define CLAUDE_MAX_SHARES 6
  struct Share {
    char  name[16];       // "Claude Code"
    float pctOfLimit;     // Share of the weekly limit, 0-100
  };

  // One entry of the response's "limits" list (newer format; may be missing).
  #define CLAUDE_MAX_LIMITS 6
  struct Limit {
    char     kind[16];    // "session", "weekly_all", "weekly_scoped", ...
    char     name[16];    // Model name for scoped limits ("Opus"), else ""
    float    pct;         // 0-100
    uint32_t resetEpoch;  // 0 if unknown
    bool     active;
  };

  struct Snapshot {
    Status   status;
    Window   win[CLAUDE_MAX_WINDOWS];
    uint8_t  winCount;
    bool     hasData;         // At least one successful fetch since boot
    uint32_t fetchedAtMs;     // millis() of last successful fetch
    int      lastHttpCode;    // Last HTTP status (negative = connection error)
    char     lastError[48];   // Short human-readable reason for the status
    uint32_t nextPollInS;     // Seconds until next attempt
    uint32_t okCount;
    uint32_t errCount;
    Extra    extra;
    Limit    limits[CLAUDE_MAX_LIMITS];
    uint8_t  limitCount;
    Share    shares[CLAUDE_MAX_SHARES];
    uint8_t  shareCount;
    char     newKey[24];      // First unrecognised top-level key in the last response ("" = none)
    bool     fetching;        // A fetch is under way (numbers update when it ends)
    uint8_t  step;            // While fetching: FetchStep (what it's doing right now)
    uint32_t fetchCount;      // Finished fetch attempts; changes when a fetch ends
  };

  void        begin();
  Snapshot    get();
  void        setPollInterval(uint32_t seconds); // Clamped to CLAUDE_POLL_MIN_S..MAX_S
  uint32_t    requestRefresh();                // Poll ASAP. Returns 0, or seconds to wait (CLAUDE_MIN_POLL_MS)
  void        dumpNextResponse();              // Print the next usage response body to Serial (debug)

  // Browser login, driven from the web app:
  //   startLogin() -> URL the user opens and approves; claude.ai then shows a code.
  //   submitLoginCode(code) -> the worker swaps it for tokens; poll loginState().
  enum class LoginState : uint8_t { IDLE, WAITING_CODE, EXCHANGING, DONE, FAILED };
  String      startLogin();
  bool        submitLoginCode(const String& code);
  LoginState  loginState(String* msg = nullptr);
  const char* loginStateText(LoginState st);
  void        logout();                        // Forget the stored login

  // Helpers
  uint32_t    nowEpoch();                      // Best-known Unix time (0 if unknown)
  int32_t     secondsUntilReset(const Window& w); // -1 if unknown
  uint32_t    ageSeconds(const Snapshot& s);   // Age of data; UINT32_MAX if none
  bool        isStale(const Snapshot& s);
  bool        simulateReset(uint32_t inSeconds);  // Test: first window "resets" in N s
  bool        simulatePct(float pct);             // Test: first window shows pct% until the next fetch
  bool        hasReset(const Window& w);       // Reset time has passed since this data was fetched
  bool        apiChanged(const Snapshot& s);   // Response shape changed or has new keys
  bool        isIdle(const Window& w);         // No window running: it starts with the next message
  float       displayPct(const Window& w);     // 0 once the window has reset, else pct
  float       displayPrecise(const Window& w); // Same, one decimal when the API gives it
  const char* statusText(Status st);
  void        formatDuration(int32_t secs, char* out, size_t len); // "42m", "2h13m", "3d4h"
  String      toJson();                        // Snapshot as JSON (no secrets)

}
