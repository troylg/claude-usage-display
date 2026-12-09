<template>
  <md-card class="login">
    <md-card-header>
      <div class="md-title">Sign in</div>
    </md-card-header>

    <md-card-content>
      <!-- Button sign-in (default) -->
      <div v-if="!usePassword">
        <div v-if="!pairing">
          <p>No password needed: you'll confirm on the device itself.</p>
          <md-button class="md-raised md-primary" @click="startPair">Sign in with device button</md-button>
        </div>
        <div v-else class="pairing">
          <div class="code mono">{{ code }}</div>
          <p>The device's screen shows the same code.<br>
             Press its <b>BOOT</b> button (or the big button) to allow this browser.</p>
          <md-progress-bar md-mode="determinate" :md-value="100 * secsLeft / timeoutS"></md-progress-bar>
          <md-button @click="cancelPair">Cancel</md-button>
        </div>
        <p v-if="message" :class="messageClass">{{ message }}</p>
        <p class="muted">This browser stays signed in afterwards.</p>
        <md-button class="md-dense" @click="usePassword = true; stopPair()">Use a password instead</md-button>
      </div>

      <!-- Password sign-in -->
      <form v-else @submit.prevent="submit">
        <md-field>
          <label>Username</label>
          <md-input v-model="user" autocomplete="username" required></md-input>
        </md-field>
        <md-field>
          <label>Password</label>
          <md-input v-model="pass" type="password" autocomplete="current-password" required></md-input>
        </md-field>
        <md-checkbox v-model="remember">Remember on this browser</md-checkbox>
        <p v-if="error" class="error-text">{{ error }}</p>
        <p class="muted">
          Unless you've changed it, the username is <b>admin</b> and the password is
          the setup WiFi password. Hold the device's small button for 2 seconds to show it.
        </p>
        <md-button type="submit" class="md-raised md-primary" :disabled="!user || !pass">Sign in</md-button>
        <md-button class="md-dense" @click="usePassword = false">Use the device button instead</md-button>
      </form>
    </md-card-content>
  </md-card>
</template>

<script>
import { api } from '../api'

export default {
  name: 'Login',
  props: { error: String },
  data() {
    return {
      usePassword: false,
      user: 'admin', pass: '', remember: false,
      pairing: false, id: '', code: '', secsLeft: 0, timeoutS: 60,
      message: '', messageClass: 'muted', timer: null, startedAt: 0,
    }
  },
  beforeDestroy() {
    this.stopPair()
  },
  methods: {
    submit() {
      this.$emit('login', { user: this.user, pass: this.pass, remember: this.remember })
    },
    async startPair() {
      this.message = ''
      try {
        const r = await api.publicPost('/api/pair-start')
        this.id = r.id
        this.code = r.code
        this.timeoutS = r.timeoutS
        this.secsLeft = r.timeoutS
        this.startedAt = Date.now()
        this.pairing = true
        this.timer = setInterval(this.poll, 1000)
      } catch (e) {
        this.message = e.message
        this.messageClass = 'error-text'
      }
    },
    async poll() {
      this.secsLeft = Math.max(0, this.timeoutS - (Date.now() - this.startedAt) / 1000)
      let r
      try {
        r = await api.publicGet('/api/pair-poll?id=' + encodeURIComponent(this.id))
      } catch (e) {
        return   // Transient; keep polling until the timeout.
      }
      if (r.state === 'approved' && r.token) {
        this.stopPair()
        this.$emit('device-key', r.token)
      } else if (r.state === 'denied' || r.state === 'expired') {
        this.stopPair()
        this.message = r.state === 'denied' ? 'Denied on the device.' : 'Timed out - try again.'
        this.messageClass = 'error-text'
      }
    },
    stopPair() {
      clearInterval(this.timer)
      this.timer = null
      this.pairing = false
    },
    cancelPair() {
      this.stopPair()   // The device request just times out.
    },
  },
}
</script>

<style scoped>
.login {
  max-width: 420px;
  margin: 24px auto;
}
.pairing {
  text-align: center;
}
.code {
  font-size: 48px;
  letter-spacing: 8px;
  margin: 12px 0 16px;
}
</style>
