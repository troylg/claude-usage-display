#pragma once
#include <Arduino.h>

// Firmware update from a web link (e.g. a GitHub release's firmware.bin).
// The download runs in its own task; poll otaUrlState() for progress.

enum OtaUrlPhase : uint8_t { OTA_URL_IDLE, OTA_URL_RUNNING, OTA_URL_DONE, OTA_URL_FAILED };

struct OtaUrlState {
  OtaUrlPhase phase;
  uint32_t    bytes;    // Written so far
  uint32_t    total;    // 0 = size unknown
  char        error[96];
};

// Starts the download. False (with a reason) if one is already running or the link is bad.
bool otaUrlStart(const String& url, String& whyNot);

OtaUrlState otaUrlState();

// True while any firmware update (file upload or link) is being written.
bool otaUrlBusy();
