<template>
  <md-card>
    <md-card-header>
      <div class="md-title">Claude account</div>
      <div class="md-subhead">{{ subhead }}</div>
    </md-card-header>

    <md-card-content>
      <!-- Logged in and not re-doing the login -->
      <div v-if="loggedIn && !flowOpen">
        <p class="ok-text">The device is logged in and reading your usage.</p>
        <p class="muted">
          This is a separate login just for this device, so it never signs out
          Claude Code on your computer.
        </p>
      </div>

      <!-- Login flow -->
      <div v-else>
        <p v-if="!wifiConnected" class="error-text">
          Connect the device to WiFi first (step 1). Logging in needs internet.
        </p>

        <ol class="steps">
          <li>
            <md-button class="md-raised md-primary" @click="start" :disabled="busy || !wifiConnected">
              {{ url ? 'Start over' : 'Start login' }}
            </md-button>
          </li>
          <li v-if="url">
            <a :href="url" target="_blank" rel="noopener">Open the Claude login page</a>
            and approve access.
          </li>
          <li v-if="codeStep">
            Copy the code it shows you and paste it here:
            <md-field>
              <label>Code</label>
              <md-input v-model="code" class="mono" autocomplete="off"></md-input>
            </md-field>
            <md-button class="md-raised md-primary" @click="submit" :disabled="busy || code.trim().length < 10">
              Submit code
            </md-button>
          </li>
        </ol>
        <p v-if="login.msg && login.state !== 'idle'" :class="msgClass">{{ login.msg }}</p>
      </div>
    </md-card-content>

    <md-card-actions>
      <md-button v-if="loggedIn && !flowOpen" @click="flowOpen = true">Log in again</md-button>
      <md-button v-if="loggedIn && !flowOpen" class="md-accent" @click="logout">
        {{ confirmLogout ? 'Tap again to log out' : 'Log out' }}
      </md-button>
      <md-button v-if="flowOpen && loggedIn" @click="cancel">Cancel</md-button>
    </md-card-actions>
  </md-card>
</template>

<script>
import { api } from '../api'

export default {
  name: 'ClaudeLoginCard',
  props: { status: Object },
  data() {
    return { url: '', code: '', busy: false, flowOpen: false, confirmLogout: false }
  },
  computed: {
    login() {
      return (this.status && this.status.login) || { state: 'idle', msg: '' }
    },
    claudeStatus() {
      return this.status && this.status.claude ? this.status.claude.status : ''
    },
    loggedIn() {
      return !!this.claudeStatus && this.claudeStatus !== 'No token'
    },
    // The device remembers a started login, so show the code box even after a page reload.
    codeStep() {
      return !!this.url || ['waiting_code', 'exchanging', 'failed'].includes(this.login.state)
    },
    wifiConnected() {
      return !!(this.status && this.status.wifi.connected)
    },
    subhead() {
      if (!this.status) return ''
      if (this.claudeStatus === 'Login failed') return 'Login expired or was revoked - log in again'
      return this.loggedIn ? 'Logged in' : 'Not logged in'
    },
    msgClass() {
      if (this.login.state === 'failed') return 'error-text'
      if (this.login.state === 'done') return 'ok-text'
      return 'muted'
    },
  },
  watch: {
    'login.state'(st) {
      if (st === 'done') {
        this.flowOpen = false
        this.url = ''
        this.code = ''
        this.$emit('changed')
      }
    },
  },
  methods: {
    async start() {
      this.busy = true
      try {
        const r = await api.post('/api/login-start')
        this.url = r.url
        this.code = ''
        this.flowOpen = true
        this.$emit('changed')
      } catch (e) {
        this.$emit('error', e)
      } finally {
        this.busy = false
      }
    },
    async submit() {
      this.busy = true
      try {
        await api.post('/api/login-code', { code: this.code.trim() })
        this.$emit('changed')
      } catch (e) {
        this.$emit('error', e)
      } finally {
        this.busy = false
      }
    },
    async logout() {
      if (!this.confirmLogout) {
        this.confirmLogout = true
        setTimeout(() => { this.confirmLogout = false }, 4000)
        return
      }
      this.confirmLogout = false
      try {
        await api.post('/api/logout')
        this.$emit('changed')
      } catch (e) {
        this.$emit('error', e)
      }
    },
    cancel() {
      this.flowOpen = false
      this.url = ''
      this.code = ''
    },
  },
}
</script>

<style scoped>
.steps {
  padding-left: 20px;
}
.steps li {
  margin-bottom: 12px;
}
a {
  color: #82b1ff;
}
</style>
