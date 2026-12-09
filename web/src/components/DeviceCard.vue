<template>
  <md-card>
    <md-card-header>
      <div class="md-title">Device</div>
      <div class="md-subhead" v-if="status">
        {{ device.version }} · up {{ uptime }} · {{ device.mac }}
      </div>
    </md-card-header>

    <md-card-content>
      <p v-if="crashText" :class="crashRecent ? 'error-text' : 'muted'" class="small">{{ crashText }}</p>
      <form @submit.prevent="save">
        <md-field>
          <label>Hostname</label>
          <md-input v-model="form.host" autocapitalize="off"></md-input>
          <span class="md-helper-text">Reach it at http://{{ form.host || 'hostname' }}.local</span>
        </md-field>

        <md-field>
          <label>Web username</label>
          <md-input v-model="form.webUser" autocapitalize="off" autocomplete="off"></md-input>
        </md-field>
        <md-field :md-toggle-password="true">
          <label>New web password (blank = unchanged)</label>
          <md-input v-model="form.webPass" type="password" autocomplete="new-password"></md-input>
        </md-field>

        <md-field>
          <label>Setup WiFi name</label>
          <md-input v-model="form.apSsid" autocomplete="off"></md-input>
        </md-field>
        <md-field :md-toggle-password="true">
          <label>Setup WiFi password (8+ characters)</label>
          <md-input v-model="form.apPass" type="password" autocomplete="off"></md-input>
          <span class="md-helper-text">Used when the device can't reach your WiFi. Shown on its screen.</span>
        </md-field>

        <md-button type="submit" class="md-raised md-primary" :disabled="busy">Save</md-button>
      </form>

      <div class="section">
        <div class="md-subheading">Signed-in browsers</div>
        <p class="muted">
          {{ sessions }} browser{{ sessions === 1 ? '' : 's' }} signed in with the device button.
        </p>
        <md-button class="md-accent" @click="signOutAll" :disabled="!sessions">
          {{ confirmSignOut ? 'Tap again to sign out all' : 'Sign out all browsers' }}
        </md-button>
      </div>

      <div class="section">
        <div class="md-subheading">Firmware update</div>
        <input type="file" accept=".bin" ref="file" @change="onFile" />
        <md-progress-bar v-if="uploadPct !== null" md-mode="determinate" :md-value="uploadPct"></md-progress-bar>
        <md-button class="md-raised" :disabled="!file || uploadPct !== null" @click="upload">Upload firmware.bin</md-button>
      </div>
    </md-card-content>

    <md-card-actions>
      <md-button @click="reboot">Restart</md-button>
      <md-button class="md-accent" @click="factoryReset">
        {{ confirmReset ? 'Tap again: erase everything' : 'Factory reset' }}
      </md-button>
    </md-card-actions>
  </md-card>
</template>

<script>
import { api, updateLogin } from '../api'
import { formatDuration } from '../format'

export default {
  name: 'DeviceCard',
  props: { status: Object },
  data() {
    return {
      form: { host: '', webUser: '', webPass: '', apSsid: '', apPass: '' },
      busy: false, confirmReset: false, confirmSignOut: false, sessions: 0, file: null, uploadPct: null,
    }
  },
  computed: {
    device() { return this.status ? this.status.device : {} },
    uptime() { return formatDuration(this.device.uptimeS) },
    crashes() { return this.device.crashes || {} },
    crashRecent() { return this.crashes.agoS != null },
    // Unexpected restarts (crash / watchdog / brownout), so a stuck "Connecting..." can be explained.
    crashText() {
      const c = this.crashes
      if (!c.total) return ''
      let t = 'Last unexpected restart: ' + c.last + ' after running ' + (c.upS < 60 ? c.upS + 's' : formatDuration(c.upS))
      if (this.crashRecent) t += ' (this boot, ' + formatDuration(c.agoS) + ' ago)'
      if (c.inARow > 1) t += ' - ' + c.inARow + ' in a row'
      return t + '. ' + c.total + ' total.'
    },
  },
  created() {
    this.load()
  },
  methods: {
    async load() {
      try {
        const s = await api.get('/api/settings')
        this.form = { host: s.host, webUser: s.webUser, webPass: '', apSsid: s.apSsid, apPass: s.apPass }
        this.sessions = s.sessions || 0
      } catch (e) {
        this.$emit('error', e)
      }
    },
    async save() {
      this.busy = true
      try {
        const r = await api.post('/api/device', this.form)
        // Keep this browser signed in with the new credentials.
        updateLogin(this.form.webUser, this.form.webPass || null)
        this.form.webPass = ''
        this.$emit('message', r.reboot ? 'Saved - restarting to apply...' : 'Saved')
      } catch (e) {
        this.$emit('error', e)
      } finally {
        this.busy = false
      }
    },
    async signOutAll() {
      if (!this.confirmSignOut) {
        this.confirmSignOut = true
        setTimeout(() => { this.confirmSignOut = false }, 4000)
        return
      }
      this.confirmSignOut = false
      try {
        await api.post('/api/sessions-clear')
        this.sessions = 0
        this.$emit('message', 'All browsers signed out')
        this.$emit('signed-out')
      } catch (e) {
        this.$emit('error', e)
      }
    },
    async reboot() {
      try {
        await api.post('/api/reboot')
        this.$emit('message', 'Restarting...')
      } catch (e) {
        this.$emit('error', e)
      }
    },
    async factoryReset() {
      if (!this.confirmReset) {
        this.confirmReset = true
        setTimeout(() => { this.confirmReset = false }, 4000)
        return
      }
      this.confirmReset = false
      try {
        await api.post('/api/factory-reset')
        this.$emit('message', 'Erased. The device restarts in setup mode with a new setup password.')
      } catch (e) {
        this.$emit('error', e)
      }
    },
    onFile(e) {
      this.file = e.target.files[0] || null
    },
    async upload() {
      this.uploadPct = 0
      try {
        await api.upload('/api/ota', this.file, p => { this.uploadPct = Math.round(p * 100) })
        this.$emit('message', 'Firmware updated - restarting...')
        this.file = null
        this.$refs.file.value = ''
      } catch (e) {
        this.$emit('error', e)
      } finally {
        this.uploadPct = null
      }
    },
  },
}
</script>

<style scoped>
.small {
  font-size: 0.85em;
}
.section {
  margin-top: 24px;
}
.section input[type=file] {
  margin: 8px 0;
  display: block;
}
</style>
