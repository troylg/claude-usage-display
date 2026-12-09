// "42m", "2h 13m", "3d 4h"
export function formatDuration(secs) {
  if (secs == null || secs < 0) return '--'
  if (secs < 3600) return Math.ceil(secs / 60) + 'm'
  if (secs < 86400) return Math.floor(secs / 3600) + 'h ' + Math.floor((secs % 3600) / 60) + 'm'
  return Math.floor(secs / 86400) + 'd ' + Math.floor((secs % 86400) / 3600) + 'h'
}

// RSSI (dBm) -> rough label
export function signalText(rssi) {
  if (!rssi) return ''
  if (rssi >= -55) return 'excellent'
  if (rssi >= -67) return 'good'
  if (rssi >= -75) return 'fair'
  return 'weak'
}
