// IANA zone -> POSIX TZ rule (what the ESP32's C library understands).
// Browsers only report the IANA name, so common zones are mapped here.
// Anything else falls back to the browser's current fixed offset (no DST).
export const ZONES = [
  ['Pacific/Honolulu', 'Hawaii', 'HST10'],
  ['America/Anchorage', 'Alaska', 'AKST9AKDT,M3.2.0,M11.1.0'],
  ['America/Los_Angeles', 'Pacific (US)', 'PST8PDT,M3.2.0,M11.1.0'],
  ['America/Vancouver', 'Pacific (Vancouver)', 'PST8PDT,M3.2.0,M11.1.0'],
  ['America/Phoenix', 'Arizona', 'MST7'],
  ['America/Denver', 'Mountain (US)', 'MST7MDT,M3.2.0,M11.1.0'],
  ['America/Edmonton', 'Mountain (Edmonton)', 'MST7MDT,M3.2.0,M11.1.0'],
  ['America/Regina', 'Saskatchewan', 'CST6'],
  ['America/Chicago', 'Central (US)', 'CST6CDT,M3.2.0,M11.1.0'],
  ['America/Winnipeg', 'Central (Winnipeg)', 'CST6CDT,M3.2.0,M11.1.0'],
  ['America/Mexico_City', 'Mexico City', 'CST6'],
  ['America/New_York', 'Eastern (US)', 'EST5EDT,M3.2.0,M11.1.0'],
  ['America/Toronto', 'Eastern (Toronto)', 'EST5EDT,M3.2.0,M11.1.0'],
  ['America/Halifax', 'Atlantic', 'AST4ADT,M3.2.0,M11.1.0'],
  ['America/St_Johns', 'Newfoundland', 'NST3:30NDT,M3.2.0,M11.1.0'],
  ['America/Sao_Paulo', 'Sao Paulo', '<-03>3'],
  ['America/Argentina/Buenos_Aires', 'Buenos Aires', '<-03>3'],
  ['UTC', 'UTC', 'UTC0'],
  ['Europe/London', 'London', 'GMT0BST,M3.5.0/1,M10.5.0'],
  ['Europe/Dublin', 'Dublin', 'GMT0IST,M3.5.0/1,M10.5.0'],
  ['Europe/Lisbon', 'Lisbon', 'WET0WEST,M3.5.0/1,M10.5.0'],
  ['Europe/Paris', 'Central Europe (Paris, Berlin, Madrid, Rome...)', 'CET-1CEST,M3.5.0,M10.5.0/3'],
  ['Europe/Athens', 'Eastern Europe (Athens, Helsinki, Kyiv...)', 'EET-2EEST,M3.5.0/3,M10.5.0/4'],
  ['Europe/Istanbul', 'Istanbul', '<+03>-3'],
  ['Europe/Moscow', 'Moscow', 'MSK-3'],
  ['Asia/Dubai', 'Dubai', '<+04>-4'],
  ['Asia/Kolkata', 'India', 'IST-5:30'],
  ['Asia/Bangkok', 'Bangkok, Jakarta', '<+07>-7'],
  ['Asia/Singapore', 'Singapore', '<+08>-8'],
  ['Asia/Shanghai', 'China', 'CST-8'],
  ['Asia/Hong_Kong', 'Hong Kong', 'HKT-8'],
  ['Asia/Tokyo', 'Tokyo', 'JST-9'],
  ['Asia/Seoul', 'Seoul', 'KST-9'],
  ['Australia/Perth', 'Perth', 'AWST-8'],
  ['Australia/Adelaide', 'Adelaide', 'ACST-9:30ACDT,M10.1.0,M4.1.0/3'],
  ['Australia/Brisbane', 'Brisbane', 'AEST-10'],
  ['Australia/Sydney', 'Sydney, Melbourne', 'AEST-10AEDT,M10.1.0,M4.1.0/3'],
  ['Pacific/Auckland', 'New Zealand', 'NZST-12NZDT,M9.5.0,M4.1.0/3'],
].map(([iana, name, posix]) => ({ iana, name, posix }))

// Same-rule aliases browsers commonly report.
const ALIASES = {
  'Europe/Berlin': 'Europe/Paris', 'Europe/Madrid': 'Europe/Paris', 'Europe/Rome': 'Europe/Paris',
  'Europe/Amsterdam': 'Europe/Paris', 'Europe/Brussels': 'Europe/Paris', 'Europe/Vienna': 'Europe/Paris',
  'Europe/Zurich': 'Europe/Paris', 'Europe/Stockholm': 'Europe/Paris', 'Europe/Oslo': 'Europe/Paris',
  'Europe/Copenhagen': 'Europe/Paris', 'Europe/Prague': 'Europe/Paris', 'Europe/Warsaw': 'Europe/Paris',
  'Europe/Budapest': 'Europe/Paris', 'Europe/Helsinki': 'Europe/Athens', 'Europe/Kiev': 'Europe/Athens',
  'Europe/Kyiv': 'Europe/Athens', 'Europe/Bucharest': 'Europe/Athens', 'Asia/Calcutta': 'Asia/Kolkata',
  'Asia/Jakarta': 'Asia/Bangkok', 'Asia/Ho_Chi_Minh': 'Asia/Bangkok', 'Asia/Kuala_Lumpur': 'Asia/Singapore',
  'Asia/Manila': 'Asia/Singapore', 'Asia/Taipei': 'Asia/Shanghai', 'Australia/Melbourne': 'Australia/Sydney',
  'Australia/Hobart': 'Australia/Sydney', 'America/Detroit': 'America/New_York',
  'America/Montreal': 'America/Toronto', 'America/Boise': 'America/Denver', 'Etc/UTC': 'UTC',
}

// POSIX offsets are inverted: UTC-5 is "<-05>5".
function fixedOffsetPosix() {
  const mins = -new Date().getTimezoneOffset()   // e.g. -300 for UTC-5
  const sign = mins >= 0 ? '+' : '-'
  const a = Math.abs(mins)
  const hh = String(Math.floor(a / 60)).padStart(2, '0')
  const mm = a % 60 ? ':' + String(a % 60).padStart(2, '0') : ''
  const label = `<${sign}${hh}${a % 60 ? String(a % 60).padStart(2, '0') : ''}>`
  return `${label}${mins > 0 ? '-' : ''}${hh.replace(/^0/, '')}${mm}`
}

// Best guess for this browser: { posix, name }
export function detectZone() {
  let iana = ''
  try { iana = Intl.DateTimeFormat().resolvedOptions().timeZone || '' } catch (e) { /* old browser */ }
  const key = ALIASES[iana] || iana
  const z = ZONES.find(z => z.iana === key)
  if (z) return { posix: z.posix, name: z.name }
  return { posix: fixedOffsetPosix(), name: (iana || 'This browser') + ' (fixed offset, no DST)' }
}
