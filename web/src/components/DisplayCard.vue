<template>
  <md-card>
    <md-card-header>
      <div class="md-title">Display</div>
      <div class="md-subhead">Time zone, update interval and night mode</div>
    </md-card-header>

    <md-card-content>
      <label class="field-label" for="tz">Time zone</label>
      <select id="tz" v-model="choice" class="native-select">
        <option v-for="z in options" :key="z.key" :value="z.key">{{ z.name }}</option>
        <option value="custom">Custom (POSIX TZ rule)...</option>
      </select>

      <md-field v-if="choice === 'custom'">
        <label>POSIX TZ rule</label>
        <md-input v-model="custom" class="mono" autocapitalize="off"></md-input>
        <span class="md-helper-text">e.g. PST8PDT,M3.2.0,M11.1.0</span>
      </md-field>

      <md-checkbox v-model="clock24">24-hour clock (17:20 instead of 5:20pm)</md-checkbox>

      <label class="field-label" for="poll">Update usage every</label>
      <select id="poll" v-model.number="pollS" class="native-select">
        <option v-for="o in pollOptions" :key="o.s" :value="o.s">{{ o.label }}</option>
      </select>

      <label class="field-label" for="night">At night</label>
      <select id="night" v-model.number="nightMode" class="native-select">
        <option :value="0">Normal brightness</option>
        <option :value="1">Dim the screen</option>
        <option :value="2">Turn the screen off</option>
      </select>
      <div v-if="nightMode" class="row">
        <label>From <input type="time" v-model="nightStart" class="native-time"></label>
        <label>to <input type="time" v-model="nightEnd" class="native-time"></label>
      </div>
      <p v-if="nightMode" class="muted">Any button press lights it for 30 seconds.</p>
      <p v-if="autoSaved" class="muted">Set automatically from this browser ({{ detected.name }}).</p>
      <p class="muted">Example: resets at <b>{{ example }}</b></p>
    </md-card-content>

    <md-card-actions>
      <md-button v-if="choice !== detectedKey" @click="useDetected">Use this browser's zone</md-button>
      <md-button class="md-raised md-primary" @click="save" :disabled="busy || !posix">Save</md-button>
    </md-card-actions>
  </md-card>
</template>

<script>
import { api } from '../api'
import { ZONES, detectZone } from '../timezones'

const DETECTED = 'detected'

const toHHMM = (m) => String(Math.floor(m / 60)).padStart(2, '0') + ':' + String(m % 60).padStart(2, '0')
const toMinutes = (t) => { const [h, m] = (t || '0:0').split(':').map(Number); return h * 60 + m }

export default {
  name: 'DisplayCard',
  data() {
    return {
      detected: detectZone(),
      choice: '',
      custom: '',
      clock24: false,
      pollS: 120,
      pollOptions: [
        { s: 120, label: '2 minutes' }, { s: 180, label: '3 minutes' },
        { s: 240, label: '4 minutes' }, { s: 300, label: '5 minutes' }, { s: 600, label: '10 minutes' },
        { s: 900, label: '15 minutes' }, { s: 1800, label: '30 minutes' }, { s: 3600, label: '60 minutes' },
      ],
      nightMode: 0,
      nightStart: '22:00',
      nightEnd: '07:00',
      busy: false,
      autoSaved: false,
    }
  },
  computed: {
    // Detected zone first (it may not be in the list), then the list.
    options() {
      const list = ZONES.map((z, i) => ({ key: String(i), name: z.name, posix: z.posix }))
      const inList = list.find(z => z.posix === this.detected.posix && z.name === this.detected.name)
      if (inList) return list
      return [{ key: DETECTED, name: this.detected.name, posix: this.detected.posix }, ...list]
    },
    detectedKey() {
      const o = this.options.find(z => z.posix === this.detected.posix && z.name === this.detected.name)
      return o ? o.key : DETECTED
    },
    posix() {
      if (this.choice === 'custom') return this.custom.trim()
      const o = this.options.find(z => z.key === this.choice)
      return o ? o.posix : ''
    },
    example() {
      const d = new Date(Date.now() + 3 * 3600 * 1000)
      d.setMinutes(20)
      return d.toLocaleTimeString([], { hour: 'numeric', minute: '2-digit', hour12: !this.clock24 })
    },
  },
  created() {
    this.load()
  },
  methods: {
    keyFor(posix) {
      if (posix === this.detected.posix) return this.detectedKey
      const o = this.options.find(z => z.posix === posix)
      return o ? o.key : null
    },
    async load() {
      try {
        const s = await api.get('/api/settings')
        this.clock24 = !!s.clock24
        if (s.pollS) this.pollS = s.pollS
        this.nightMode = s.nightMode || 0
        if (s.nightStart != null) this.nightStart = toHHMM(s.nightStart)
        if (s.nightEnd != null) this.nightEnd = toHHMM(s.nightEnd)
        if (!s.tz) {
          // Never set: use this browser's zone straight away.
          this.choice = this.detectedKey
          await this.save(true)
          return
        }
        const key = this.keyFor(s.tz)
        if (key) this.choice = key
        else { this.choice = 'custom'; this.custom = s.tz }
      } catch (e) {
        this.$emit('error', e)
      }
    },
    useDetected() {
      this.choice = this.detectedKey
    },
    async save(auto) {
      this.busy = true
      try {
        await api.post('/api/clock', { tz: this.posix, clock24: this.clock24 ? '1' : '0' })
        if (auto !== true) {
          await api.post('/api/poll', { seconds: this.pollS })
          await api.post('/api/night', { mode: this.nightMode, start: toMinutes(this.nightStart), end: toMinutes(this.nightEnd) })
        }
        this.autoSaved = auto === true
        if (auto !== true) this.$emit('message', 'Saved')
      } catch (e) {
        this.$emit('error', e)
      } finally {
        this.busy = false
      }
    },
  },
}
</script>

<style scoped>
.field-label {
  display: block;
  font-size: 12px;
  opacity: 0.7;
  margin-bottom: 4px;
}
.native-time {
  margin: 0 12px 0 6px;
  padding: 6px;
  background: #424242;
  color: #fff;
  border: 1px solid #666;
  border-radius: 4px;
}
.native-select {
  width: 100%;
  padding: 8px;
  margin-bottom: 12px;
  background: #424242;
  color: #fff;
  border: 1px solid #666;
  border-radius: 4px;
  font-size: 15px;
}
</style>
