#ifndef TASK_NETWORK_H
#define TASK_NETWORK_H

#include <Arduino.h>
#include <ArduinoLog.h>
#include <IPAddress.h>
#include <AsyncTCP.h>
#include <ESPAsyncWebServer.h>
#include <WiFi.h>
#include <stdint.h>

enum class NET_JOB:uint8_t        { ACCESS_POINT, STATION };
enum class NET_JOB_STATUS:uint8_t { CONNECTED, DISCONNECTED };
typedef void (*onNetStatusUpdateFn) (NET_JOB, NET_JOB_STATUS);

#ifndef FIRMWARE_VERSION            // Normally set from the git tag by tools/version.py
#define FIRMWARE_VERSION "v1.2.0"
#endif

/**
 * WiFi + web server.
 *
 * Credentials come from task_prefs (NVS), never from the source. Behaviour:
 *  - No WiFi configured            -> setup access point + captive portal.
 *  - WiFi configured but no link   -> keeps trying; after AP_FALLBACK_MS the
 *                                     setup AP comes up too, so it can be fixed.
 *  - Connected                     -> setup AP shuts down once nobody is on it.
 * The setup AP name/password are shown on the OLED while it's active.
 */
namespace task_net {

  #define NET_AP_FALLBACK_MS     20000UL           // No router link this long -> start setup AP
  #define NET_AP_STOP_DELAY_MS   5000UL            // Connected this long (and AP empty) -> stop AP
  #define NET_STA_RETRY_MS       30000UL           // Router retry interval while the AP is up
  #define NET_FORCE_AP_MS        (10UL * 60 * 1000) // Setup AP on demand (button hold)

  void            setup(onNetStatusUpdateFn onNetStatusUpdateCb);
  void            loop();                          // Call often (~every 50 ms)

  /** WiFi */
  bool            isWifiConnected();
  uint8_t         lastDisconnectReason();          // 201 = network not found, 15/202/204 = wrong password
  IPAddress       getStationIp();
  int32_t         getRssi();
  // Last time a working connection was lost since boot (reason 0 = none). Kept after reconnecting.
  // Failed join tries don't count (see failsSinceConnect / lastDisconnectReason).
  bool            lastDrop(uint8_t* reason, uint32_t* agoS, uint16_t* count);
  const char*     reasonText(uint8_t reason);      // "weak link", "bad password", ...
  uint16_t        failsSinceConnect();             // Failed join tries since the last connect
  bool            isApActive();
  IPAddress       getAccessPointIp();
  uint8_t         apClientCount();
  void            reconnect();                     // Re-read credentials and join (thread-safe)
  void            forceSetupAp(uint32_t ms = NET_FORCE_AP_MS);
  String          scanJson();                      // Async scan: {"scanning":true} or {"networks":[...]}
  String          getMacAddrStr();

  /** Web server, for adding routes from other modules */
  AsyncWebServer* getServer();
  bool            checkAuth(AsyncWebServerRequest* request);   // Web app login (task_prefs)

}

#endif
