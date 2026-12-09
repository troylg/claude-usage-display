<template>
  <md-card>
    <md-card-header>
      <div class="md-title">WiFi</div>
      <div class="md-subhead">{{ subhead }}</div>
    </md-card-header>

    <md-card-content>
      <div v-if="status">
        <p v-if="wifi.connected" class="ok-text">
          Connected to <b>{{ wifi.ssid }}</b> - {{ wifi.ip }} ({{ signal }})
        </p>
        <p v-else-if="wifi.configured && trying" class="muted">
          Connecting to <b>{{ wifi.ssid }}</b>...
        </p>
        <p v-else-if="wifi.configured" class="error-text">
          Can't connect to <b>{{ wifi.ssid }}</b>. Check the name and password.
        </p>
        <p v-else class="muted">No WiFi network set up yet.</p>

        <p v-if="wifi.lastDrop" class="muted">
          Connection lost {{ dropAgo }} ago ({{ wifi.lastDrop.text }}, reason {{ wifi.lastDrop.reason }})
          · lost {{ wifi.lastDrop.count }} {{ wifi.lastDrop.count === 1 ? 'time' : 'times' }} since restart
        </p>

        <p v-if="wifi.connected && ap.active && !setup" class="muted">
          On your own network, open
          <a :href="'http://' + wifi.ip + '/'">http://{{ wifi.ip }}</a> or
          <a :href="'http://' + device.host + '.local/'">http://{{ device.host }}.local</a>.
          The setup network <b>{{ ap.ssid }}</b> turns off once you disconnect from it.
        </p>
      </div>

      <div class="row">
        <md-button @click="scan" :disabled="scanning">{{ scanning ? 'Scanning...' : 'Find networks' }}</md-button>
      </div>
      <md-list v-if="networks.length" class="md-dense nets">
        <md-list-item v-for="n in networks" :key="n.ssid" @click="pick(n)">
          <span class="md-list-item-text">{{ n.ssid }}</span>
          <span class="muted">{{ n.secure ? 'secured' : 'open' }} · {{ signalOf(n.rssi) }}</span>
        </md-list-item>
      </md-list>

      <form @submit.prevent="save">
        <md-field>
          <label>Network name (case-sensitive)</label>
          <md-input v-model="ssid" autocomplete="off" autocapitalize="off" required></md-input>
        </md-field>
        <md-field :md-toggle-password="true">
          <label>{{ keepPassHint ? 'Password (leave blank to keep the saved one)' : 'Password' }}</label>
          <md-input v-model="pass" type="password" autocomplete="new-password"></md-input>
        </md-field>
        <p class="muted small">2.4 GHz networks only - the ESP32 can't see 5 GHz.</p>
        <md-button type="submit" class="md-raised md-primary" :disabled="busy || !ssid">Save &amp; connect</md-button>
        <div v-if="result" class="result" :class="result.cls">{{ result.text }}</div>
      </form>
    </md-card-content>

    <md-card-actions>
      <md-button v-if="wifi && wifi.configured && !setup" class="md-accent" @click="forget">
        {{ confirmForget ? 'Tap again to forget' : 'Forget network' }}
      </md-button>
    </md-card-actions>
  </md-card>
</template>

<script>
import { api } from '../api'
import { signalText } from '../format'

const CONNECT_GRACE_S = 30   // Device retries for ~20 s before it calls a network unreachable

export default {
  name: 'WifiCard',
  props: { status: Object, setup: Boolean },   // setup: on the device's setup WiFi (no sign-in)
  data() {
    return {
      ssid: '', pass: '', loaded: false,
      networks: [], scanning: false,
      busy: false, connecting: false, confirmForget: false, savedSsid: '', savedAt: 0, now: Date.now(),
    }
  },
  computed: {
    wifi() { return this.status ? this.status.wifi : null },
    ap() { return this.status ? this.status.ap : {} },
    device() { return this.status ? this.status.device : {} },
    signal() { return this.wifi ? signalText(this.wifi.rssi) + ' signal' : '' },
    dropAgo() {
      const s = this.wifi && this.wifi.lastDrop ? this.wifi.lastDrop.agoS : 0
      if (s < 60) return s + 's'
      if (s < 3600) return Math.floor(s / 60) + 'm'
      if (s < 86400) return Math.floor(s / 3600) + 'h'
      return Math.floor(s / 86400) + 'd'
    },
    subhead() {
      if (!this.wifi) return ''
      if (this.wifi.connected) return 'Online'
      if (this.ap.active) return 'Setup mode - device network "' + this.ap.ssid + '"'
      return 'Offline'
    },
    // Feedback after "Save & connect": connecting -> connected / failed (with the reason).
    result() {
      if (!this.savedAt || !this.wifi) return null
      const w = this.wifi
      if (w.connected && w.ssid === this.savedSsid) {
        return { cls: 'ok-text', text: '✓ Connected to ' + w.ssid + ' (' + w.ip + ')' }
      }
      // The first attempt often reports a failure (even "wrong password") and then
      // connects a second later, so only judge once the attempt has had time to finish.
      if (this.saveSecs < CONNECT_GRACE_S) return { cls: 'muted', text: 'Connecting to ' + this.savedSsid + '...' }
      const why = w.reason === 201 ? 'network not found (check the name; 5 GHz networks are not supported)'
        : [15, 202, 204].includes(w.reason) ? 'wrong password'
        : w.reason ? 'reason ' + w.reason : 'no response'
      return { cls: 'error-text', text: '✗ Couldn\'t connect to ' + this.savedSsid + ': ' + why }
    },
    saveSecs() { return this.savedAt ? (this.now - this.savedAt) / 1000 : Infinity },
    // Still within a connection attempt: just saved, or the device just booted.
    trying() {
      return this.saveSecs < CONNECT_GRACE_S || (this.device.uptimeS || 0) < CONNECT_GRACE_S
    },
    keepPassHint() {
      return this.wifi && this.wifi.configured && this.ssid === this.wifi.ssid
    },
  },
  watch: {
    status: {
      immediate: true,
      handler(s) {
        if (s && !this.loaded) { this.ssid = s.wifi.ssid; this.loaded = true }
        if (s && s.wifi.connected) this.connecting = false
      },
    },
  },
  created() {
    this.tick = setInterval(() => { this.now = Date.now() }, 1000)
  },
  beforeDestroy() {
    clearInterval(this.tick)
  },
  methods: {
    signalOf(rssi) { return signalText(rssi) },
    pick(n) {
      this.ssid = n.ssid
      this.pass = ''
    },
    async scan() {
      this.scanning = true
      this.networks = []
      try {
        for (let i = 0; i < 20; i++) {
          const r = await api.get('/api/scan')
          if (r.networks) {
            this.networks = r.networks.sort((a, b) => b.rssi - a.rssi)
            break
          }
          await new Promise(res => setTimeout(res, 1000))
        }
      } catch (e) {
        this.$emit('error', e)
      } finally {
        this.scanning = false
      }
    },
    async save() {
      this.busy = true
      try {
        const params = { ssid: this.ssid }
        // A blank password for the saved network means "keep it".
        if (this.pass || !this.keepPassHint) params.pass = this.pass
        await api.post('/api/wifi', params)
        this.pass = ''
        this.connecting = true
        this.savedSsid = this.ssid
        this.savedAt = Date.now()
        this.$emit('changed')
      } catch (e) {
        this.$emit('error', e)
      } finally {
        this.busy = false
      }
    },
    async forget() {
      if (!this.confirmForget) {
        this.confirmForget = true
        setTimeout(() => { this.confirmForget = false }, 4000)
        return
      }
      this.confirmForget = false
      try {
        await api.post('/api/wifi-forget')
        this.ssid = ''
        this.$emit('changed')
      } catch (e) {
        this.$emit('error', e)
      }
    },
  },
}
</script>

<style scoped>
.nets {
  max-height: 260px;
  overflow-y: auto;
  margin-bottom: 8px;
}
.small {
  font-size: 0.85em;
}
.result {
  margin-top: 8px;
  font-weight: 500;
}
a {
  color: #82b1ff;
}
</style>
