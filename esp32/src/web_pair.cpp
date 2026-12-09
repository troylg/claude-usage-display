#include "web_pair.h"
#include <Preferences.h>
#include <esp_system.h>
#include <task_prefs.h>

namespace {

  SemaphoreHandle_t _lock = nullptr;
  struct Lock {
    Lock()  { if (!_lock) _lock = xSemaphoreCreateMutex(); xSemaphoreTake(_lock, portMAX_DELAY); }
    ~Lock() { xSemaphoreGive(_lock); }
  };

  String    _sessions[PAIR_MAX_SESSIONS];   // Oldest first
  uint8_t   _count = 0;

  PairState _state = PairState::NONE;
  String    _id;
  char      _code[5] = "";
  uint32_t  _startedMs = 0;
  String    _token;                          // Issued on approval, handed out once

  String randomHex(size_t bytes) {
    static const char* HEX_CHARS = "0123456789abcdef";
    String s;
    for (size_t i = 0; i < bytes; i++) {
      uint8_t b = (uint8_t)esp_random();
      s += HEX_CHARS[b >> 4]; s += HEX_CHARS[b & 15];
    }
    return s;
  }

  void save() {
    String joined;
    for (uint8_t i = 0; i < _count; i++) { if (i) joined += ','; joined += _sessions[i]; }
    Preferences p;
    p.begin(PREFS_NAMESPACE, false);
    p.putString("sessions", joined);
    p.end();
  }

  void addSession(const String& t) {
    if (_count == PAIR_MAX_SESSIONS) {           // Drop the oldest
      for (uint8_t i = 1; i < _count; i++) _sessions[i - 1] = _sessions[i];
      _count--;
    }
    _sessions[_count++] = t;
    save();
  }

  // Call with the lock held.
  void expireIfStale() {
    if (_state == PairState::PENDING && millis() - _startedMs > PAIR_TIMEOUT_MS) _state = PairState::EXPIRED;
  }
}

void pairBegin() {
  Lock l;
  Preferences p;
  p.begin(PREFS_NAMESPACE, true);
  String joined = p.isKey("sessions") ? p.getString("sessions", "") : String();
  p.end();
  _count = 0;
  int start = 0;
  while (start < (int)joined.length() && _count < PAIR_MAX_SESSIONS) {
    int comma = joined.indexOf(',', start);
    if (comma < 0) comma = joined.length();
    String t = joined.substring(start, comma);
    if (t.length() == 32) _sessions[_count++] = t;
    start = comma + 1;
  }
}

bool pairCheckToken(const String& auth) {
  if (!auth.startsWith("Bearer ")) return false;
  String t = auth.substring(7); t.trim();
  if (t.length() != 32) return false;
  Lock l;
  for (uint8_t i = 0; i < _count; i++) if (_sessions[i] == t) return true;
  return false;
}

bool pairStart(String& id, String& code, String& err) {
  Lock l;
  expireIfStale();
  if (_state == PairState::PENDING) { err = "Another sign-in is waiting on the device - try again in a minute"; return false; }
  _id = randomHex(16);
  snprintf(_code, sizeof(_code), "%04u", (unsigned)(esp_random() % 10000));
  _startedMs = millis();
  _token = "";
  _state = PairState::PENDING;
  id = _id; code = _code;
  return true;
}

PairState pairPoll(const String& id, String& token) {
  Lock l;
  if (!_id.length() || id != _id) return PairState::EXPIRED;
  expireIfStale();
  PairState st = _state;
  if (st == PairState::APPROVED) {
    token = _token;
    _token = ""; _id = ""; _state = PairState::NONE;   // One-time hand-out
  } else if (st == PairState::DENIED || st == PairState::EXPIRED) {
    _id = ""; _state = PairState::NONE;
  }
  return st;
}

const char* pairStateText(PairState st) {
  switch (st) {
    case PairState::NONE:     return "none";
    case PairState::PENDING:  return "pending";
    case PairState::APPROVED: return "approved";
    case PairState::DENIED:   return "denied";
    case PairState::EXPIRED:  return "expired";
  }
  return "?";
}

bool pairPending(char* code, size_t len, uint32_t* secsLeft) {
  Lock l;
  expireIfStale();
  if (_state != PairState::PENDING) return false;
  strlcpy(code, _code, len);
  if (secsLeft) *secsLeft = (PAIR_TIMEOUT_MS - (millis() - _startedMs)) / 1000;
  return true;
}

void pairButton(bool approve) {
  Lock l;
  expireIfStale();
  if (_state != PairState::PENDING) return;
  if (approve) {
    _token = randomHex(16);
    addSession(_token);
    _state = PairState::APPROVED;
  } else {
    _state = PairState::DENIED;
  }
}

uint8_t pairSessionCount() {
  Lock l;
  return _count;
}

void pairClearSessions() {
  Lock l;
  _count = 0;
  save();
}
