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
        <div class="fw-modes">
          <md-button v-for="m in fwModes" :key="m.id" :class="fwMode === m.id ? 'md-raised md-primary' : ''"
                     :disabled="updating" @click="fwMode = m.id">{{ m.label }}</md-button>
        </div>

        <div v-if="fwMode === 'latest'">
          <p v-if="latest.checking" class="muted">Checking GitHub for the latest version...</p>
          <p v-else-if="latest.error" class="error-text small">{{ latest.error }}</p>
          <template v-else>
            <p>
              Latest: <b>{{ latest.tag }}</b>
              <span class="muted">({{ latest.date }})</span> · this device: <b>{{ device.version }}</b>
              <span v-if="upToDate" class="muted"> · up to date</span>
            </p>
            <md-button class="md-raised" :disabled="updating" @click="installUrl(latest.url)">
              {{ upToDate ? 'Reinstall ' : 'Install ' }}{{ latest.tag }}
            </md-button>
          </template>
          <p class="muted small">From <a :href="releasesPage" target="_blank" rel="noopener">{{ fwRepo }}</a>. The device downloads it itself.</p>
        </div>

        <div v-if="fwMode === 'file'">
          <input type="file" accept=".bin" ref="file" @change="onFile" />
          <md-button class="md-raised" :disabled="!file || updating" @click="upload">Upload firmware.bin</md-button>
        </div>

        <div v-if="fwMode === 'link'">
          <md-field>
            <label>Link to a firmware .bin file</label>
            <md-input v-model="fwLink" autocapitalize="off" autocomplete="off" placeholder="https://..."></md-input>
          </md-field>
          <md-button class="md-raised" :disabled="!fwLink.trim() || updating" @click="installUrl(fwLink.trim())">Install from link</md-button>
        </div>

        <p v-if="fwStage" class="small">{{ fwStage }}</p>
        <md-progress-bar v-if="updating" :md-mode="uploadPct === null ? 'indeterminate' : 'determinate'" :md-value="uploadPct || 0"></md-progress-bar>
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

// Where "Latest from GitHub" looks. Its newest release must include a firmware.bin.
const FW_REPO = 'troylg/claude-usage-display'

export default {
  name: 'DeviceCard',
  props: { status: Object },
  data() {
    return {
      form: { host: '', webUser: '', webPass: '', apSsid: '', apPass: '' },
      busy: false, confirmReset: false, confirmSignOut: false, sessions: 0, file: null, uploadPct: null,
      fwRepo: FW_REPO,
      fwModes: [{ id: 'latest', label: 'Latest from GitHub' }, { id: 'file', label: 'Upload a file' }, { id: 'link', label: 'From a link' }],
      fwMode: 'latest', fwLink: '', fwStage: '', updating: false,
      latest: { checking: true, error: '', tag: '', date: '', url: '' },
    }
  },
  computed: {
    device() { return this.status ? this.status.device : {} },
    uptime() { return formatDuration(this.device.uptimeS) },
    releasesPage() { return 'https://github.com/' + FW_REPO + '/releases' },
    // "v1.8.1-3-gabc1234-dirty" is a dev build, newer than or different from any release.
    upToDate() { return !!this.latest.tag && this.device.version === this.latest.tag },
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
    this.checkLatest()
  },
  beforeDestroy() {
    clearTimeout(this.pollTimer)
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
    // GitHub's API allows browser requests, so the page asks it directly.
    async checkLatest() {
      this.latest = { checking: true, error: '', tag: '', date: '', url: '' }
      try {
        const res = await fetch('https://api.github.com/repos/' + FW_REPO + '/releases/latest')
        if (!res.ok) throw new Error(res.status === 404 ? 'No releases yet' : 'GitHub answered ' + res.status)
        const r = await res.json()
        const asset = (r.assets || []).find(a => a.name === 'firmware.bin')
        if (!asset) throw new Error('The latest release (' + r.tag_name + ') has no firmware.bin')
        this.latest = {
          checking: false, error: '', tag: r.tag_name,
          date: new Date(r.published_at).toLocaleDateString(), url: asset.browser_download_url,
        }
      } catch (e) {
        const msg = e instanceof TypeError ? "Couldn't reach GitHub (is this phone or computer online?)" : e.message
        this.latest = { checking: false, error: msg + '. You can still upload a file.', tag: '', date: '', url: '' }
      }
    },
    async installUrl(url) {
      this.updating = true
      this.uploadPct = null
      this.fwStage = 'Starting download...'
      try {
        await api.post('/api/ota-url', { url })
        this.pollOta()
      } catch (e) {
        this.updating = false
        this.fwStage = ''
        this.$emit('error', e)
      }
    },
    async pollOta() {
      let s
      try {
        s = await api.get('/api/ota-url')
      } catch (e) {
        // Lost contact near the end usually means it's already restarting.
        if (this.uploadPct >= 99) return this.finishOta()
        this.pollTimer = setTimeout(this.pollOta, 1000)
        return
      }
      if (s.phase === 'running') {
        if (s.total) {
          this.uploadPct = Math.round(s.bytes * 100 / s.total)
          this.fwStage = 'Downloading and installing... ' + this.uploadPct + '%'
        } else {
          this.fwStage = 'Downloading and installing... ' + Math.round(s.bytes / 1024) + ' KB'
        }
        this.pollTimer = setTimeout(this.pollOta, 1000)
      } else if (s.phase === 'done') {
        this.finishOta()
      } else {
        this.updating = false
        this.uploadPct = null
        this.fwStage = ''
        this.$emit('error', new Error(s.error || 'Update failed'))
      }
    },
    finishOta() {
      this.updating = false
      this.uploadPct = null
      this.fwStage = 'Installed - the device is restarting. Reload this page in about 30 seconds.'
      this.$emit('message', 'Firmware updated - restarting...')
    },
    onFile(e) {
      this.file = e.target.files[0] || null
    },
    async upload() {
      this.updating = true
      this.uploadPct = 0
      this.fwStage = 'Uploading...'
      try {
        await api.upload('/api/ota', this.file, p => { this.uploadPct = Math.round(p * 100) })
        this.file = null
        this.$refs.file.value = ''
        this.finishOta()
      } catch (e) {
        this.fwStage = ''
        this.$emit('error', e)
      } finally {
        this.updating = false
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
.fw-modes {
  display: flex;
  flex-wrap: wrap;
  margin: 8px 0;
}
.fw-modes .md-button {
  margin: 0 8px 8px 0;
}
.section input[type=file] {
  margin: 8px 0;
  display: block;
}
</style>
