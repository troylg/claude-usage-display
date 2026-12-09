// Small fetch wrapper for the device's /api endpoints.
//
// Signing in stores an Authorization header value:
//   "Bearer <key>"  - from button sign-in; kept in localStorage (stays signed in)
//   "Basic <b64>"   - username/password; sessionStorage, or localStorage with "remember me"

const KEY = 'claudeUsageAuth2';

function storedAuth() {
  try {
    return sessionStorage.getItem(KEY) || localStorage.getItem(KEY) || '';
  } catch (e) {
    return '';
  }
}

let auth = storedAuth();

export class AuthError extends Error {}

export function hasLogin() {
  return !!auth;
}

function store(value, persist) {
  auth = value;
  try {
    sessionStorage.setItem(KEY, auth);
    if (persist) localStorage.setItem(KEY, auth);
    else localStorage.removeItem(KEY);
  } catch (e) { /* storage unavailable: keep in memory only */ }
}

export function setLogin(user, pass, remember) {
  store('Basic ' + btoa(unescape(encodeURIComponent(user + ':' + pass))), remember);
}

export function setDeviceKey(token) {
  store('Bearer ' + token, true);
}

// After changing the web login while signed in with a password: keep using it.
// pass === null keeps the current password. Button sign-in keys are unaffected.
export function updateLogin(user, pass) {
  if (!user || !auth.startsWith('Basic ')) return;
  let remember = false;
  try { remember = !!localStorage.getItem(KEY); } catch (e) { /* ignore */ }
  if (pass === null) {
    const decoded = decodeURIComponent(escape(atob(auth.slice(6))));
    pass = decoded.slice(decoded.indexOf(':') + 1);
  }
  setLogin(user, pass, remember);
}

export function clearLogin() {
  auth = '';
  try {
    sessionStorage.removeItem(KEY);
    localStorage.removeItem(KEY);
  } catch (e) { /* ignore */ }
}

async function call(method, path, params, withAuth = true) {
  const opts = { method, headers: {} };
  if (withAuth) opts.headers.Authorization = auth;
  if (params) {
    opts.headers['Content-Type'] = 'application/x-www-form-urlencoded';
    opts.body = new URLSearchParams(params).toString();
  }
  const res = await fetch(path, opts);
  if (res.status === 401) throw new AuthError('Login required');
  let data = {};
  try { data = await res.json(); } catch (e) { /* non-JSON */ }
  if (!res.ok) throw new Error(data.error || ('HTTP ' + res.status));
  return data;
}

export const api = {
  get: (path) => call('GET', path),
  post: (path, params) => call('POST', path, params || {}),
  publicGet: (path) => call('GET', path, null, false),
  publicPost: (path) => call('POST', path, {}, false),

  // Firmware upload with progress (fetch has no upload progress).
  upload(path, file, onProgress) {
    return new Promise((resolve, reject) => {
      const xhr = new XMLHttpRequest();
      const form = new FormData();
      form.append('firmware', file, file.name);
      xhr.open('POST', path);
      xhr.setRequestHeader('Authorization', auth);
      xhr.upload.onprogress = (e) => { if (e.lengthComputable && onProgress) onProgress(e.loaded / e.total); };
      xhr.onload = () => {
        let data = {};
        try { data = JSON.parse(xhr.responseText); } catch (e) { /* ignore */ }
        if (xhr.status === 401) reject(new AuthError('Login required'));
        else if (xhr.status >= 200 && xhr.status < 300) resolve(data);
        else reject(new Error(data.error || ('HTTP ' + xhr.status)));
      };
      xhr.onerror = () => reject(new Error('Upload failed (connection lost)'));
      xhr.send(form);
    });
  },
};
