/**
 * claude_config.h - EVERY tunable for the Claude usage display lives here.
 *
 * The usage API is undocumented, so if Anthropic changes something, this is
 * the first (and usually only) file to edit. See README.md.
 */
#pragma once

/* ---------------------------------------------------------------------------
 * Endpoints & OAuth (same values Claude Code itself uses)
 * ------------------------------------------------------------------------- */
#define CLAUDE_USAGE_URL        "https://api.anthropic.com/api/oauth/usage"
#define CLAUDE_TOKEN_URL        "https://console.anthropic.com/v1/oauth/token"
#define CLAUDE_OAUTH_CLIENT_ID  "9d1c250a-e61b-44d9-88ed-5944d1962f5e"
#define CLAUDE_BETA_HEADER      "oauth-2025-04-20"     // "anthropic-beta" header value
// Browser login (started from the device's web page; the device does the code exchange).
#define CLAUDE_AUTH_URL         "https://claude.ai/oauth/authorize"
#define CLAUDE_REDIRECT_URI     "https://console.anthropic.com/oauth/code/callback"
#define CLAUDE_SCOPES           "org:create_api_key user:profile user:inference"
#define CLAUDE_LOGIN_TIMEOUT_MS (15UL * 60 * 1000)     // A started login must be finished within this
// Cloudflare blocks some default user agents; any normal-looking UA works.
#define CLAUDE_USER_AGENT       "claude-usage-display/1.0"

/* ---------------------------------------------------------------------------
 * Usage response shape
 *   { "five_hour": { "utilization": 42.0, "resets_at": "2026-11-28T22:00:00+00:00" }, ... }
 * ------------------------------------------------------------------------- */
#define CLAUDE_JSON_PCT_FIELD    "utilization"
#define CLAUDE_JSON_RESET_FIELD  "resets_at"
#define CLAUDE_JSON_PRECISE_FIELD "utilization_precise"   // One decimal (95.1); "utilization" is rounded up
// Multiply the API value by this to get 0-100. Use 100.0 if the API ever returns 0-1.
#define CLAUDE_PCT_SCALE         1.0f
#define CLAUDE_JSON_DOC_SIZE     12288                 // ArduinoJson buffer (bytes); response ~3.5 KB, many keys

/**
 * Usage windows to read: { JSON key, short label (<= 3 chars), window length in seconds }.
 * The FIRST TWO are shown on the main screen; all of them on the info screen.
 * Keys missing or null in the response are simply hidden.
 * The length places the pace marker (how far through the window you are).
 */
#define CLAUDE_WINDOW_LIST                      \
  { "five_hour",        "5h", 5UL * 3600  },    \
  { "seven_day",        "Wk", 7UL * 86400 },    \
  { "seven_day_opus",   "Op", 7UL * 86400 },    \
  { "seven_day_sonnet", "Sn", 7UL * 86400 },
#define CLAUDE_MAX_WINDOWS 6

// Top-level keys the usage response is known to have (seen 2026-12-04, plus other plans).
// A key NOT in this list that has a value (not null) blinks the "!" on the Details screen only
// ("API changed: no impact"), is named on Help 2/2 ("New key: ...") and in /claude's
// "newKey", so the firmware can be updated to use it. A reply the firmware can't read blinks
// the "!" on the main screens too. Unknown null keys are ignored: the response carries
// many code-named features that are null unless your account has them.
#define CLAUDE_KNOWN_KEYS                                                           \
  "five_hour", "seven_day", "seven_day_opus", "seven_day_sonnet",                   \
  "seven_day_oauth_apps", "seven_day_sonnet_max", "seven_day_cowork",               \
  "seven_day_omelette", "seven_day_overage_included", "omelette_promotional",       \
  "extra_usage", "limits", "spend", "seven_day_breakdown", "weekly_scoped_shares",  \
  "member_dashboard_available", "usage_credits_settings_path", "promo_credits",     \
  "pace", "indicator", "message_limit", "usage_scopes",                             \
  "tangelo", "iguana_necktie", "nimbus_quill", "cinder_cove", "copper_kite",        \
  "brass_thimble", "harbor_lantern", "maple_sundial", "wattle_ember",               \
  "amber_ladder", "granite_teacup", "amber_cistern", "amber_cistern_offer",         \
  "juniper_tide", "cedar_ember", "starry_waterfall", "amber_gauge"

/* ---------------------------------------------------------------------------
 * Timing
 * ------------------------------------------------------------------------- */
#define CLAUDE_POLL_MS            (120UL * 1000)        // Default poll interval (changeable in the web app)
#define CLAUDE_POLL_MIN_S         120                  // Fastest allowed: 30 s, 1 min and 1.5 min hit HTTP 429
#define CLAUDE_POLL_MAX_S         3600
#define CLAUDE_MIN_POLL_MS        (15UL * 1000)        // Ignore manual refreshes faster than this
#define CLAUDE_ERROR_RETRY_MS     (60UL * 1000)        // Retry after network/5xx errors (max)
#define CLAUDE_NET_RETRY_FIRST_MS (5UL * 1000)         // Network errors retry 5s, 10s, 20s, 40s, then the max
#define CLAUDE_WIFI_SETTLE_MS     3000                 // Wait after WiFi connects before the first request
#define CLAUDE_RATE_LIMIT_FIRST_MS (2UL * 60 * 1000)   // 429/403 backoff: 2, 4, then 8 min (a power cycle
#define CLAUDE_RATE_LIMIT_MS      (8UL * 60 * 1000)    //   often works after a few min); Retry-After if sooner
#define CLAUDE_AUTH_RETRY_MS      (30UL * 60 * 1000)   // Retry after the login was rejected
#define CLAUDE_STALE_MS           (15UL * 60 * 1000)   // Show "STALE" if data older than this
#define CLAUDE_TOKEN_MARGIN_S     300                  // Refresh access token this early (seconds)
#define CLAUDE_HTTP_TIMEOUT_MS    15000

/* ---------------------------------------------------------------------------
 * TLS
 *   1 = verify certificates with include/claude_root_ca.h (recommended)
 *   0 = skip verification (use temporarily if certs change and you can't
 *       run tools/update_root_ca.sh yet)
 * ------------------------------------------------------------------------- */
#define CLAUDE_TLS_VERIFY         1

/* ---------------------------------------------------------------------------
 * Background task / storage / debug
 * ------------------------------------------------------------------------- */
#define CLAUDE_TASK_STACK         12288
#define CLAUDE_TASK_CORE          1                    // Core 0 = WiFi stack; TLS there trips the idle watchdog
#define CLAUDE_NVS_NAMESPACE      "claude"
#define CLAUDE_DEBUG              1                    // Serial logging (never prints tokens)

/* ---------------------------------------------------------------------------
 * Web endpoints (on the existing web server, port 80)
 *   GET  /claude        -> current usage as JSON (no secrets)
 * The web app's own endpoints live under /api (see src/web_api.cpp).
 * ------------------------------------------------------------------------- */
#define CLAUDE_WEB_ENABLED        1
