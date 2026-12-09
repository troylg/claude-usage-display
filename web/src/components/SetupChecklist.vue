<template>
  <md-card class="checklist" :class="{ done: allDone }">
    <md-card-header>
      <div class="md-title">{{ allDone ? 'All set' : 'Setup' }}</div>
      <div class="md-subhead">{{ doneCount }} of {{ steps.length }} done</div>
    </md-card-header>

    <md-card-content>
      <div v-for="(s, i) in steps" :key="s.key" class="step" :class="{ ok: s.ok, next: i === nextIndex, open: isOpen(s) }">
        <div class="head" :class="{ clickable: s.form }" @click="toggle(s)">
          <div class="box">{{ s.ok ? '✓' : i + 1 }}</div>
          <div class="text">
            <div class="title">{{ s.title }}</div>
            <div class="detail">{{ s.ok ? s.okText : s.todo }}</div>
          </div>
          <div v-if="s.form" class="chev">{{ isOpen(s) ? '▾' : '▸' }}</div>
        </div>
        <!-- v-show keeps half-filled forms when a step is closed and reopened -->
        <div v-if="s.form" v-show="isOpen(s)" class="body">
          <WifiCard v-if="s.form === 'wifi'" class="embedded" :status="status"
                    @error="e => $emit('error', e)" @changed="$emit('changed')" />
          <ClaudeLoginCard v-else-if="s.form === 'claude'" class="embedded" :status="status"
                           @error="e => $emit('error', e)" @changed="$emit('changed')" />
          <DisplayCard v-else-if="s.form === 'display'" class="embedded"
                       @error="e => $emit('error', e)" @message="m => $emit('message', m)" />
        </div>
      </div>
    </md-card-content>
  </md-card>
</template>

<script>
import WifiCard from './WifiCard.vue'
import ClaudeLoginCard from './ClaudeLoginCard.vue'
import DisplayCard from './DisplayCard.vue'

export default {
  name: 'SetupChecklist',
  components: { WifiCard, ClaudeLoginCard, DisplayCard },
  props: { status: Object },
  // Open/closed per step, once the user clicks it. Untouched steps: open while not done.
  data() { return { opened: {} } },
  computed: {
    steps() {
      const st = this.status
      const wifi = st ? st.wifi : {}
      const claude = st ? st.claude : {}
      const dev = st ? st.device : {}
      const loggedIn = !!claude.status && claude.status !== 'No token' && claude.status !== 'Login failed'
      return [
        {
          title: 'Device on WiFi',
          ok: !!wifi.connected,
          okText: 'Connected to ' + (wifi.ssid || 'WiFi') + ' (' + (wifi.ip || '') + ')',
          todo: 'Pick your network and enter its password.',
          key: 'wifi', form: 'wifi',
        },
        {
          title: 'This browser signed in',
          ok: !!st,
          okText: 'You can change settings from here.',
          todo: 'Sign in with the device button.',
          key: 'browser',
        },
        {
          title: 'Claude account linked',
          ok: loggedIn,
          okText: 'The device can read your usage.',
          todo: claude.status === 'Login failed'
            ? 'The saved login stopped working. Log in again.'
            : 'Log the device in to your Claude account.',
          key: 'claude', form: 'claude',
        },
        {
          title: 'Display settings',
          ok: !!dev.tzSet,
          okText: 'Time zone set. Also: clock format, update interval, night mode.',
          todo: 'Choose your time zone so reset times are correct.',
          key: 'display', form: 'display',
        },
        {
          title: 'Usage showing on the device',
          ok: claude.status === 'OK' && claude.ageS >= 0,
          okText: 'Updated ' + (claude.ageS < 60 ? 'just now' : Math.round(claude.ageS / 60) + ' min ago') + '.',
          key: 'usage',
          todo: loggedIn ? 'Waiting for the first update (' + (claude.error || claude.status || '...') + ')'
                         : 'Finish the steps above.',
        },
      ]
    },
    doneCount() { return this.steps.filter(s => s.ok).length },
    allDone() { return this.doneCount === this.steps.length },
    nextIndex() { return this.steps.findIndex(s => !s.ok) },
  },
  methods: {
    isOpen(s) {
      return s.key in this.opened ? this.opened[s.key] : !s.ok
    },
    toggle(s) {
      if (s.form) this.$set(this.opened, s.key, !this.isOpen(s))
    },
  },
}
</script>

<style scoped>
.checklist {
  flex-basis: 100% !important;
  max-width: none !important;
}
.step {
  padding: 10px 8px;
  border-radius: 6px;
  margin-bottom: 6px;
  background: rgba(255, 255, 255, 0.04);
}
.step.next {
  outline: 2px solid #ffcc00;
}
.head {
  display: flex;
  align-items: center;
  gap: 12px;
}
.head.clickable {
  cursor: pointer;
}
.chev {
  font-size: 18px;
  opacity: 0.7;
  padding: 0 4px;
}
.body {
  margin-top: 8px;
}
/* Forms inside a step: no second card frame or title (the step is the title). */
.body >>> .embedded {
  margin: 0;
  box-shadow: none;
  background: transparent;
}
.body >>> .embedded > .md-card-header {
  display: none;
}
.box {
  flex: 0 0 32px;
  height: 32px;
  border-radius: 6px;
  border: 2px solid #888;
  display: flex;
  align-items: center;
  justify-content: center;
  font-weight: bold;
  font-size: 18px;
}
.step.ok .head {
  display: flex;
  align-items: center;
  gap: 12px;
}
.head.clickable {
  cursor: pointer;
}
.chev {
  font-size: 18px;
  opacity: 0.7;
  padding: 0 4px;
}
.body {
  margin-top: 8px;
}
/* Forms inside a step: no second card frame or title (the step is the title). */
.body >>> .embedded {
  margin: 0;
  box-shadow: none;
  background: transparent;
}
.body >>> .embedded > .md-card-header {
  display: none;
}
.box {
  background: #2e7d32;
  border-color: #2e7d32;
  color: #fff;
}
.text {
  flex: 1;
  min-width: 0;
}
.title {
  font-weight: 500;
}
.detail {
  opacity: 0.7;
  font-size: 0.9em;
}
.step.ok .title {
  opacity: 0.8;
}
</style>
