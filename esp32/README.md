# Claude Usage Display

> Using or setting up a device? The plain-language guide is the main [README](../README.md). This file is developer notes.

Shows Claude plan usage (5-hour + weekly windows) on the OLED. The ESP32 calls Anthropic's usage API directly over WiFi. No computer needed after setup.

Nothing personal is compiled in: WiFi, logins and the Claude account are all set up from the device's web page and stored in NVS.

## Setup
1. Flash it: `pio run -t upload`.
2. The screen shows **Setup Info** with a network name (`ClaudeUsage-XXXX`) and password. Join that network from your phone or laptop. The setup page should open by itself; if it doesn't, browse to the **Device:** address (`http://192.168.4.1`).
3. That page only sets up WiFi (no sign-in needed there): tap *Find networks*, pick yours (2.4 GHz), enter its password, *Save & connect*.
4. When it connects, the page (and the screen's **Local:** line) shows the device's address. Rejoin your normal WiFi and open it, or `http://claude-usage-xxxx.local` (xxxx = the last 4 characters of the setup WiFi name, in lower case).
5. Tap **Sign in with device button**, check the 4-digit code matches the screen, and press the board's **BOOT** button. That browser stays signed in. (Or use a password: **admin** plus the setup password on the screen.)
6. Finish the **Setup** checklist: each step drops down into its form (Claude account, Display settings).
7. Optional: in the **Device** card, change the web password, hostname, or setup network name/password.

## Buttons
Everything uses the dev board's **BOOT** button (EN is a hardware reset):

- **Click:** next screen: main -> week by app -> details (paid extra usage, model limits) -> connections (WiFi + signal / IP / Claude + server reply) -> QR code + address -> help (button) -> help (symbols)
- **Double-click:** on the main screen, refresh now (rate-limited to once per 15 s); elsewhere, same as two clicks
- **Sign-in request on screen:** click = allow, double-click = deny
- **Hold 1 s:** on any other screen, back to the main screen. On the main screen: turn the setup network on for 10 minutes and show its name/password (for when you've changed routers or forgot the web password)

If the device can't reach its saved WiFi for 20 s, the setup network comes on by itself.

## Web app
Source in `../web` (Vue 2 + vue-material). It's built into the firmware, so there's no SPIFFS upload step:

```
cd ../web && npm install   # once
npm run esp32              # builds and writes esp32/src/web_app.h
cd ../esp32 && pio run -t upload
```

Firmware can also be updated from the **Device** card (upload `.pio/build/nodemcu-32s/firmware.bin`).

## Where to change things
| What | File |
|---|---|
| WiFi, web login, hostname, setup network, Claude login | the web app (stored in NVS) |
| URLs, client id, headers, JSON field names, windows shown, poll/backoff timing, TLS on/off | `include/claude_config.h` |
| Setup-network timing (fallback delay, retry) | `lib/Tasks/task_network.h` |
| Screen layout, fonts, text | `src/usage_screen.cpp` |
| Button actions | `onBtnAction()` in `src/main.cpp` |
| Web API | `src/web_api.cpp` |
| Web pages | `../web/src` |
| Auth / fetch / parse / login logic | `lib/ClaudeUsage/claude_usage.cpp` |
| Trusted HTTPS root certificates | `tools/update_root_ca.sh` (regenerates `include/claude_root_ca.h`) |

## If it stops working
Check the web page, the screen's details view, `http://<device-ip>/claude`, or the serial monitor (`[claude]` / `[WIFI]` lines).
- **WiFi won't connect:** the serial log shows `disconnected, reason N`. 201 = network name not found (names are case-sensitive; 5 GHz networks aren't visible). 15/202/204 = wrong password.
- **No token / Login failed:** log in again from the Claude account card.
- **Network error right after an Anthropic change:** the certificates may have changed. Run `tools/update_root_ca.sh` and reflash, or set `CLAUDE_TLS_VERIFY 0` temporarily.
- **Bad response / HTTP error:** the undocumented API changed. Compare the serial log with the field names and URLs in `claude_config.h`.
- **Locked out:** sign in with the device button - no password needed. Otherwise *Factory reset* in the Device card erases everything; or erase flash with `pio run -t erase` and reflash. A new setup password is generated either way.

## Notes
- The usage endpoint is undocumented and may change without notice.
- Token counts aren't available from this API. Only percentages and reset times are.
- The device has its own login, separate from Claude Code's, so it never logs your Mac out. Its refresh token rotates and is stored in NVS.
