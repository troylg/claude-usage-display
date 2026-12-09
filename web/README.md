# claude-usage-web

Web app for the Claude Usage Display (ESP32 in `../esp32`): usage, WiFi setup,
Claude login and device settings. Vue 2 + vue-material. It talks to the device's
JSON API (`/api/*`, see `../esp32/src/web_api.h`).

## Setup
```
npm install
```

## Build into the firmware
```
npm run esp32
```
Builds `dist/`, gzips every file and writes `../esp32/src/web_app.h`. Then flash
the ESP32 (`cd ../esp32 && pio run -t upload`). VS Code: *Run Build Task* does the same.

## Develop against a real device
```
DEVICE_URL=http://<device-ip> npm run serve
```
Hot-reloads locally and proxies `/api` to the device. To avoid retyping, put
`DEVICE_URL=http://<device-ip>` in `.env.local` (gitignored).

## Notes
- `NODE_OPTIONS=--openssl-legacy-provider` is set in the scripts because this
  webpack 4 toolchain needs it on Node 17+.
- Don't use dynamic `import()`: the device serves a fixed list of files.
