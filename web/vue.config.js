// Single app.js + app.css (the ESP32 serves a fixed list of embedded files).
//
// Dev server: `DEVICE_URL=http://<device-ip> npm run serve` proxies /api to a
// real device. Put DEVICE_URL in .env.local (gitignored) to avoid retyping it.
const device = process.env.DEVICE_URL

module.exports = {
  configureWebpack: {
    optimization: {
      splitChunks: false
    },
    output: {
      filename: 'app.js',
      chunkFilename: 'app.js',
    }
  },
  css: { extract: { filename: 'app.css' } },   // Fixed name (no hash) like app.js
  productionSourceMap: false,
  publicPath: '',
  devServer: device ? { proxy: { '/api': { target: device }, '/claude': { target: device } } } : {},
}
