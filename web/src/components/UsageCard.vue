<template>
  <md-card>
    <md-card-header>
      <div class="md-title">Usage</div>
      <div class="md-subhead">{{ statusLine }}</div>
    </md-card-header>

    <md-card-content>
      <p v-if="!windows.length" class="muted">No usage data yet.</p>
      <div v-for="w in windows" :key="w.key" class="window">
        <div class="row between">
          <span class="label">{{ w.name }}</span>
          <span class="pct">{{ Math.round(w.pct) }}%</span>
        </div>
        <md-progress-bar md-mode="determinate" :md-value="Math.min(100, w.pct)"
                         :class="{ 'md-accent': w.pct >= 80 }"></md-progress-bar>
        <div class="muted small">resets {{ w.resetText }}</div>
      </div>
      <p v-if="claude && claude.error" class="error-text">{{ claude.error }}</p>
      <p v-if="claude && claude.status === 'API changed'" class="error-text">
        Claude changed how usage is reported, so the numbers shown are the last good ones.
        The firmware needs an update to read the new format.
      </p>
    </md-card-content>

    <md-card-actions>
      <md-button @click="refresh" :disabled="busy">Refresh now</md-button>
    </md-card-actions>
  </md-card>
</template>

<script>
import { api } from '../api'
import { formatDuration } from '../format'

const NAMES = {
  five_hour: '5-hour window',
  seven_day: 'Weekly',
  seven_day_opus: 'Weekly (Opus)',
  seven_day_sonnet: 'Weekly (Sonnet)',
}

// "at 5:20 PM (in 3h 28m)" / "Tue 5:00 PM (in 4d 2h)"
function resetText(w) {
  // Claude starts a window with the first message after the last one ended.
  if (!w.resetAt || w.resetInS === 0) return 'not started - starts with your next message'
  if (!(w.resetInS >= 0)) return 'time unknown'
  const inText = 'in ' + formatDuration(w.resetInS)
  if (!w.resetAt) return inText
  const d = new Date(Math.round(w.resetAt / 60) * 60 * 1000)   // resets land on :59:59
  const time = d.toLocaleTimeString([], { hour: 'numeric', minute: '2-digit' })
  const day = w.resetInS > 20 * 3600 ? d.toLocaleDateString([], { weekday: 'short' }) + ' ' : 'at '
  return day + time + ' (' + inText + ')'
}

export default {
  name: 'UsageCard',
  props: { status: Object },
  data() {
    return { busy: false }
  },
  computed: {
    claude() {
      return this.status && this.status.claude
    },
    windows() {
      const w = (this.claude && this.claude.windows) || {}
      return Object.keys(w).map(key => ({
        key,
        name: NAMES[key] || key,
        pct: w[key].pct,
        resetText: resetText(w[key]),
      }))
    },
    statusLine() {
      const c = this.claude
      if (!c) return 'Loading...'
      if (c.ageS < 0) return c.status
      const age = c.ageS < 60 ? 'just now' : formatDuration(c.ageS) + ' ago'
      return (c.stale ? 'STALE - ' : '') + c.status + ' - updated ' + age
    },
  },
  methods: {
    async refresh() {
      this.busy = true
      try {
        await api.post('/api/refresh')
      } catch (e) {
        this.$emit('error', e)
      }
      setTimeout(() => { this.busy = false }, 15000)   // Device rate-limits manual refreshes.
    },
  },
}
</script>

<style scoped>
.window {
  margin-bottom: 16px;
}
.between {
  justify-content: space-between;
}
.label {
  font-weight: 500;
}
.pct {
  font-size: 1.3em;
}
.small {
  font-size: 0.85em;
  margin-top: 2px;
}
</style>
