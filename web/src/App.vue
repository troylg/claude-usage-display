<template>
  <div id="app">
    <md-app md-mode="reveal">
      <md-app-toolbar class="md-primary">
        <span class="md-title">Claude Usage</span>
        <div class="md-toolbar-section-end" v-if="loggedIn && !setupAp">
          <md-button @click="logoutWeb">Sign out</md-button>
        </div>
      </md-app-toolbar>

      <md-app-content>
        <!-- On the device's setup WiFi: WiFi only, no sign-in (see SetupApPage) -->
        <SetupApPage v-if="setupAp" :status="status" @error="showError" @changed="refreshStatus" />

        <Login v-else-if="!loggedIn && probed" :error="loginError" @login="onLogin" @device-key="onDeviceKey" />

        <div v-else-if="loggedIn" class="cards">
          <SetupChecklist :status="status" @error="showError" @message="showMessage" @changed="refreshStatus" />
          <UsageCard :status="status" @error="showError" />
          <DeviceCard :status="status" @error="showError" @message="showMessage" @signed-out="onAuthLost" />
        </div>

        <md-snackbar md-position="center" :md-duration="6000" :md-active.sync="snackShow" md-persistent>
          <span>{{ snackText }}</span>
        </md-snackbar>
      </md-app-content>
    </md-app>
  </div>
</template>

<script>
import { api, AuthError, hasLogin, setLogin, setDeviceKey, clearLogin } from './api'
import Login from './components/Login.vue'
import UsageCard from './components/UsageCard.vue'
import DeviceCard from './components/DeviceCard.vue'
import SetupApPage from './components/SetupApPage.vue'
import SetupChecklist from './components/SetupChecklist.vue'

const POLL_MS = 3000

export default {
  name: 'App',
  components: { Login, SetupApPage, SetupChecklist, UsageCard, DeviceCard },
  data() {
    return {
      loggedIn: hasLogin(),
      probed: hasLogin(),   // Not signed in: first check whether this is the setup WiFi
      loginError: '',
      status: null,
      offline: false,
      snackShow: false,
      snackText: '',
      timer: null,
    }
  },
  created() {
    this.refreshStatus()
    this.timer = setInterval(() => { if (this.loggedIn || this.setupAp) this.refreshStatus() }, POLL_MS)
  },
  beforeDestroy() {
    clearInterval(this.timer)
  },
  computed: {
    // The device answers status without sign-in only on its setup WiFi.
    setupAp() { return !!(this.status && this.status.ap && this.status.ap.here) },
  },
  methods: {
    async refreshStatus() {
      try {
        this.status = await api.get('/api/status')
        if (this.offline) { this.offline = false; this.snackShow = false }
      } catch (e) {
        if (e instanceof AuthError) return this.loggedIn ? this.onAuthLost() : null
        if (!this.loggedIn) return   // Not the setup WiFi: show sign-in
        if (!this.offline) {
          this.offline = true
          this.showMessage('Lost contact with the device - retrying...')
        }
      } finally {
        this.probed = true
      }
    },
    async onLogin({ user, pass, remember }) {
      setLogin(user, pass, remember)
      try {
        this.status = await api.get('/api/status')
        this.loggedIn = true
        this.loginError = ''
      } catch (e) {
        clearLogin()
        this.loginError = e instanceof AuthError ? 'Wrong username or password' : e.message
      }
    },
    async onDeviceKey(token) {
      setDeviceKey(token)
      this.loggedIn = true
      this.loginError = ''
      this.refreshStatus()
    },
    onAuthLost() {
      clearLogin()
      this.loggedIn = false
      this.status = null
      this.loginError = 'Please sign in again'
    },
    logoutWeb() {
      clearLogin()
      this.loggedIn = false
      this.status = null
    },
    showError(e) {
      if (e instanceof AuthError) return this.onAuthLost()
      this.showMessage(e.message || String(e))
    },
    showMessage(text) {
      this.snackText = text
      this.snackShow = true
    },
  },
}
</script>

<style>
.cards {
  display: flex;
  flex-wrap: wrap;
  gap: 12px;
  align-items: flex-start;
}
.cards > .md-card {
  flex: 1 1 340px;
  max-width: 520px;
  margin: 0;
}
.md-app {
  min-height: 100vh;
}
.muted {
  opacity: 0.7;
}
.error-text {
  color: #ff8a80;
}
.ok-text {
  color: #b9f6ca;
}
.row {
  display: flex;
  gap: 8px;
  flex-wrap: wrap;
  align-items: center;
}
code, .mono {
  font-family: ui-monospace, Menlo, Consolas, monospace;
}
</style>
