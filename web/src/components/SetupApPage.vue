<template>
  <div class="ap-page">
    <md-card>
      <md-card-header>
        <div class="md-title">Step 1: connect the device to your WiFi</div>
        <div class="md-subhead">
          You're on the device's setup network. Only WiFi can be set up from here,
          because logging in to Claude needs the internet.
        </div>
      </md-card-header>
    </md-card>

    <WifiCard v-if="!done" :status="status" :setup="true"
              @error="e => $emit('error', e)" @changed="$emit('changed')" />

    <md-card class="next" :class="{ ready: done }">
      <md-card-header>
        <div class="md-title">Step 2: finish setup on your own WiFi</div>
      </md-card-header>
      <md-card-content>
        <p v-if="!done" class="muted">Available once the device is connected.</p>
        <template v-else>
          <p class="ok-text">✓ The device is connected to <b>{{ wifi.ssid }}</b>.</p>
          <ol>
            <li>Reconnect this computer or phone to <b>{{ wifi.ssid }}</b>.</li>
            <li>
              Open <a class="addr mono" :href="'http://' + wifi.ip + '/'">http://{{ wifi.ip }}</a>
              <span class="muted">(also shown on the device's screen)</span>.
            </li>
            <li>Sign in there and finish the remaining steps.</li>
          </ol>
          <p class="muted">
            The setup network <b>{{ ap.ssid }}</b> turns off once you disconnect from it.
          </p>
        </template>
      </md-card-content>
    </md-card>
  </div>
</template>

<script>
import WifiCard from './WifiCard.vue'

export default {
  name: 'SetupApPage',
  components: { WifiCard },
  props: { status: Object },
  computed: {
    wifi() { return this.status.wifi },
    ap() { return this.status.ap },
    done() { return !!this.wifi.connected },
  },
}
</script>

<style scoped>
.ap-page {
  max-width: 560px;
  margin: 0 auto;
  display: flex;
  flex-direction: column;
  gap: 12px;
}
.ap-page > .md-card {
  margin: 0;
}
.next:not(.ready) {
  opacity: 0.6;
}
.next.ready {
  outline: 2px solid #2e7d32;
}
.addr {
  font-size: 1.3em;
  font-weight: bold;
}
ol li {
  margin-bottom: 8px;
}
a {
  color: #82b1ff;
}
</style>
