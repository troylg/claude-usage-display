import Vue from 'vue'
import App from './App.vue'

// One import per component: the combined 'vue-material/dist/components' bundles all ~35.
import MdApp from 'vue-material/dist/components/MdApp'
import MdButton from 'vue-material/dist/components/MdButton'
import MdCard from 'vue-material/dist/components/MdCard'
import MdCheckbox from 'vue-material/dist/components/MdCheckbox'
import MdContent from 'vue-material/dist/components/MdContent'
import MdField from 'vue-material/dist/components/MdField'
import MdList from 'vue-material/dist/components/MdList'
import MdProgress from 'vue-material/dist/components/MdProgress'
import MdSnackbar from 'vue-material/dist/components/MdSnackbar'
import MdToolbar from 'vue-material/dist/components/MdToolbar'
import 'vue-material/dist/vue-material.min.css'
import 'vue-material/dist/theme/default-dark.css'

Vue.use(MdApp)
Vue.use(MdButton)
Vue.use(MdCard)
Vue.use(MdCheckbox)
Vue.use(MdContent)
Vue.use(MdField)
Vue.use(MdList)
Vue.use(MdProgress)
Vue.use(MdSnackbar)
Vue.use(MdToolbar)

Vue.config.productionTip = false

new Vue({
  render: h => h(App),
}).$mount('#app')
