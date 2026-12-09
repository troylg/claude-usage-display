#pragma once

/**
 * Sets the time zone automatically when none is configured: one HTTP request
 * to ip-api.com (IP geolocation, no key) for the IANA zone name, mapped to the
 * POSIX rule the C library needs. Only runs while task_prefs tz is empty, so a
 * zone chosen in the web app always wins. Call often; it rate-limits itself.
 */
void tzAutoLoop();
