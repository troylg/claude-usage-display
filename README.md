# Claude Usage Display

A small screen for your desk that shows **how much of your Claude plan you've used** and **when it resets**. It checks by itself over WiFi every couple of minutes. Once it's set up, your computer doesn't need to be on.

```
5 │ 42%  5:20'     1h13m        ← 5-hour limit: 42% used, resets at 5:20, 1 h 13 min from now
h │      [███████░░░░░░░░]
W │ 18%  Tu 9:00.   3d4h        ← weekly limit: 18% used, resets Tuesday 9:00
k │      [███░░░░░░░░░░░░]
Refresh In: 1m45s       WiFi    ← next check, WiFi signal
```

## Parts to buy

You only need three parts, a USB cable, and a charger. **No soldering.**

| | Part | What to look for |
| --- | --- | --- |
| 1 | **ESP32 board, 30-pin** | Search for **"ESP32 30-pin DevKit V1"** (ESP-WROOM-32). It's the style with a **mounting hole in each corner** (the holes aren't used; it's just how to recognise the right board), **two rows of 15 pins**, and a **BOOT** button. Micro-USB or USB-C socket: either works. Avoid the "WROOM-**32U**" version (it needs an external antenna). |
| 2 | **0.96" OLED display** | **128 × 64**, **I2C**, **4 pins** labelled **GND, VCC, SCL, SDA**, SSD1306 chip. The yellow-and-blue version looks best. |
| 3 | **4 female-to-female jumper wires** | Also called "Dupont" wires, 10–20 cm long. They push onto the pins. |
| 4 | **USB cable** | Fits your board's socket, and carries **data** (some cheap cables only charge). |
| 5 | **USB phone charger** | Any wall charger. |
| 6 | **3D-printed case** *(optional, recommended)* | Protects the board and holds the screen. Search a 3D-model site for "ESP32 30-pin 0.96 OLED case". |

![The display (left) wired to the ESP32 board (right) with 4 wires](images/wired-overview.jpg)

## Wiring (4 wires)

Push each wire from a pin on the display to the pin with the matching label on the ESP32 board. **Go by the printed labels**, not the position:

| Display pin | ESP32 pin | Suggested wire colour |
| --- | --- | --- |
| **GND** | **GND** | black |
| **VCC** | **3V3** (*not* VIN or 5V) | red |
| **SCL** | **D22** | blue |
| **SDA** | **D21** | green |

On the ESP32, **3V3** and **GND** are at one end of a pin row, next to the BOOT button. **D21** and **D22** are near the other end of the same row (there are two pins between them, RX0 and TX0).

<p>
  <img src="images/wiring-esp32.jpg" alt="ESP32 end: blue on D22, green on D21, black on GND, red on 3V3" width="58%">
  <img src="images/wiring-display.jpg" alt="Display end: black on GND, red on VCC, blue on SCL, green on SDA" width="38%">
</p>

Then [load the software](#building-your-own) and [set it up](#setting-it-up-step-by-step).

> **Got a finished device from someone?** Skip all of this and go straight to [setting it up](#setting-it-up-step-by-step).

> **Unofficial project.** This is a hobby project. It is **not made, supported or endorsed by Anthropic**. It reads your usage the same way the Claude Code app does, using a part of Claude's service that isn't publicly documented, so it may stop working if Anthropic changes something. If that happens, the screen says so.

---

## Contents

- [Parts to buy](#parts-to-buy) and [wiring](#wiring-4-wires)
- [Before you start](#before-you-start)
- [Setting it up, step by step](#setting-it-up-step-by-step) (about 10 minutes)
- [Reading the screen](#reading-the-screen)
- [The button](#the-button)
- [Everyday things](#everyday-things) (updates, moving house, giving it away)
- [If something's wrong](#if-somethings-wrong)
- [Your privacy](#your-privacy)
- [Building your own](#building-your-own) (only if you don't have a finished unit)
- [For developers](#for-developers)
- [License](#license)

---

## Before you start

- **The device** and a **USB cable**.
- A **USB phone charger** (the plug that goes in the wall). A computer's USB port works too.
- Your **home WiFi name and password**. The device only works with **2.4 GHz** WiFi. Almost every home router has a 2.4 GHz network, so this is rarely a problem. See [the 2.4 GHz question](#my-wifi-isnt-in-the-list) if your network doesn't show up.
- A **phone, tablet or computer** with a web browser.
- A **Claude account** (Pro, Max, Team, etc.).

The device has one button you'll use, labelled **BOOT**. (If there's a second button labelled **EN** or **RST**, that one just restarts it.)

---

## Setting it up, step by step

### First, why setup works the way it does

The device needs your home WiFi password, but it has no keyboard. So the first time you turn it on, it creates **its own small, temporary WiFi network**. Think of it as a hotel's WiFi that exists only for setup.

The overall plan is:

1. Your phone **joins the device's temporary network**.
2. You **type your home WiFi name and password** into a page that appears.
3. The device **joins your home WiFi**.
4. Your phone **goes back to your home WiFi**, and the device's temporary network switches itself off.
5. You **open the device's settings page** over your home WiFi and finish setup there (linking your Claude account).

Steps 1 and 4 are the ones that catch people out: your phone has to **leave** your home WiFi for a minute, then **come back** to it. That's normal.

---

### Step 1: Plug it in

Plug the device into a USB charger. After a few seconds the screen shows **Setup Info**:

```
Setup Info
Join: ClaudeUsage-D290      ← the device's temporary network
Pass: k7mxq2ra              ← its password
Device: 192.168.4.1
```

Your network name and password will be different. Leave this screen up; you'll need what it shows.

> **Doesn't show Setup Info?**
> - **"WiFi not working"** is the same screen with a different title. Carry on.
> - **Usage numbers or "Connecting"** means it was set up before (for example by whoever gave it to you). **Hold the BOOT button for 1 second** to bring up Setup Info.
> - **Blank screen**: try another USB cable or charger.

---

### Step 2: Join the device's network with your phone

1. On your phone, open **Settings → WiFi** (on a computer, click the WiFi icon).
2. Pick the network named on the device's screen, e.g. **ClaudeUsage-D290**.
3. Type the **Pass** shown on the device's screen.

**Your phone will probably warn you that this network has no internet.** That's expected, because the device's network only leads to the device. Choose the option that keeps you connected:

- **iPhone / iPad:** if a page pops up, use it (that's the setup page). If it asks, choose **Use Without Internet** or **Keep Trying WiFi**.
- **Android:** if it says *"Network has no internet access"*, tap **Stay connected** / **Keep**. If a notification says *"Sign in to network"*, tap it.
- **Computer:** ignore any "No internet" message.

---

### Step 3: Tell the device your home WiFi

The setup page usually opens by itself after step 2. If it doesn't, open your web browser and type **192.168.4.1** in the address bar.

The page is titled **"Step 1: connect the device to your WiFi"**. (The page numbers its own steps; don't worry that they don't match this guide.)

1. Tap **Find networks** and pick **your home WiFi** from the list. Or type its name exactly; capital letters matter (`MyHome` and `myhome` are different).
2. Type your **home WiFi password**.
3. Tap **Save & connect**.
4. Wait up to 30 seconds. The device's screen shows its progress:

   ```
   Connecting
   ✓ WiFi MyHome         good
   ✓ IP 192.168.0.212    ← the device's address on your home WiFi
   ▶ Claude              ← not linked yet: that's step 7
   ```

5. When it connects, the page shows a green **"Step 2: finish setup on your own WiFi"** box with an address like **http://192.168.0.212**. **Write that address down** or take a screenshot. (Don't worry if you forget it: the device can show it again. See step 5.)

> **It says "Can't connect"?** Check the WiFi name and password and try again. The device's screen shows the reason, such as "bad password" or "not found". See [If something's wrong](#if-somethings-wrong).

---

### Step 4: Put your phone back on your home WiFi

This is the step people miss. Your phone is still on the device's temporary network, which doesn't lead anywhere else.

1. Go back to **Settings → WiFi**.
2. Join **your normal home WiFi** again.

The device's temporary network switches itself off shortly after you leave it. From now on, the device and your phone talk to each other over your home WiFi.

---

### Step 5: Open the device's settings page

With your phone back on your home WiFi, open your web browser and go to the address from step 3, for example **http://192.168.0.212**.

**Lost the address?** Any of these works:
- **Click the BOOT button** on the device a few times until the **QR code** screen appears, then point your phone's camera at it. The address is also written next to the code.
- Or type **http://claude-usage-d290.local** in your browser. Use the last 4 characters from the device's network name in step 2, in lower case. (This works on most iPhones, Macs and Windows PCs, but not every Android phone.)

> **Page won't open?** Make sure your phone really is back on your **home** WiFi, the same one the device joined.

---

### Step 6: Sign in to the settings page

The settings page is protected so that other people on your WiFi can't change it. Signing in is easy, because you prove it's you by pressing the device's button:

1. Tap **Sign in with device button**.
2. A **4-digit code** appears on the web page **and** on the device's screen. Check that they match.
3. **Click the BOOT button** once.

That's it. This browser stays signed in, so you won't have to do this again on this phone. Repeat it on any other phone or computer you want to use.

> No button handy? Tap **Use a password instead**: the username is **admin** and the password is the **Pass** from the device's setup screen in step 1.

---

### Step 7: Link your Claude account

The page shows a **Setup** checklist. Work down it; each item opens when you tap it.

1. Open **Claude account** and tap **Start login**.
2. Tap **Open the Claude login page**. A Claude page opens. Log in if asked, then **approve** access.
3. Claude shows you a **code**. **Copy** it.
4. Go back to the device's page, **paste** the code into the **Code** box, and tap **Submit code**.
5. It says **"The device is logged in and reading your usage."**

This login is just for the device. It **won't log you out** of Claude anywhere else.

---

### Step 8: Check the display settings

Open **Display settings** in the checklist:

| Setting | What it does |
| --- | --- |
| **Time zone** | Usually filled in for you. Needed so reset times show in your local time. |
| **24-hour clock** | `17:20` instead of `5:20`. |
| **Update usage every** | How often it checks. Leave it at 2 minutes; Claude refuses faster checks. |
| **At night** | Keep the screen on, **dim** it, or **turn it off** between times you choose. Pressing the button lights it up for 30 seconds. |

Tap **Save**. Within a minute or so, every item in the checklist turns green and the device shows your usage. **You're done!**

---

## Reading the screen

### Main screen

```
5 │ 42%  5:20'     1h13m
h │      [███████░░░░░░░░]
W │ 18%  Tu 9:00.   3d4h
k │      [███░░░░░░░░░░░░]
Refresh In: 1m45s       WiFi
```

- **5h** (top): your **5-hour** limit. **Wk** (bottom): your **weekly** limit.
- **42%**: how much of that limit you've used. The bar shows the same thing. While it's checking, a small **spinning circle** replaces the number.
- **5:20**: when that limit resets, in your time zone. The **little dot** after the time means AM (dot at the top) or PM (dot at the bottom). If it isn't today, the day comes first (`Tu 9:00`).
- **1h13m**: time left until it resets.
- **"Waiting for use"**: that limit hasn't started counting yet. It starts with your next Claude message.
- **WiFi icon** (bottom right): signal strength. Three arcs = strong. Faint arcs with no dot = not connected.

**Bottom line:**

| It says | Meaning |
| --- | --- |
| `Refresh In: 1m45s` | All good. Next check in 1 minute 45 seconds. |
| `Refreshing...` | Checking right now. |
| `Getting usage...` (numbers spinning) | Just started: WiFi is up and the first numbers are on their way. |
| ⚠ `Network error, retry 5s` (numbers spinning) | Just started, but Claude can't be reached yet. It keeps trying every few seconds. |
| `Refresh failed` | That check didn't work. The previous numbers stay up and it tries again. |
| ⚠ `Network error` | It can't reach Claude right now. It keeps trying by itself. |
| ⚠ `Rate limited` | Claude asked it to slow down. It waits and tries again by itself. |
| `STALE  Last 20:00` | No fresh numbers for a while (20 minutes here). Usually a WiFi problem. |
| ⚠ `API changed` / blinking `!` | Claude changed something on its side, and the device needs a software update. |
| `API changed: no impact` + blinking `!` (Details only) | Claude added something new to its reply. Everything still works; Help: Symbols names it (`New key: ...`). |

### Other screens (click BOOT to go to the next one)

1. **Main**: described above.
2. **Week by app**: how your weekly usage splits between the ways you use Claude (for example Claude Code and the Claude app). Together they make up the weekly number on the Main screen.
3. **Details**: **Paid Extra Usage** (whether it's on, and how much you've spent) and any model-specific weekly limits.
4. **Connections**: a check-list of WiFi (with signal strength), IP address and Claude. ✓ = working, ✗ = problem, with the reason underneath. **Look here first if something seems wrong.**
5. **QR code**: scan it with your phone's camera to open the settings page.
6. **Help: Button**: what the button does.
7. **Help: Symbols**: what the ⚠, the blinking `!` and the time dot mean.

---

## The button

Everything uses the **BOOT** button.

| Do this | It does this |
| --- | --- |
| **Click** | Next screen. |
| **Double-click** on the Main screen | Check usage right now. |
| **Hold for 1 second** | On any other screen: back to the Main screen. On the Main screen: turn the temporary setup network back on for 10 minutes and show its name and password (for a new router or WiFi password). |
| **Click** while a sign-in code is showing | Allow that browser to sign in. |
| **Double-click** while a sign-in code is showing | Refuse it. |
| **Any press** at night | Light the screen up for 30 seconds. |

---

## Everyday things

**Updating the software.** On the device's settings page, open the **Device** card. Under **Firmware update**, **Latest from GitHub** shows the newest version and the one you have; tap **Install**. The device downloads it, installs it and restarts by itself, and your settings are kept. If that doesn't work, download **firmware.bin** from this project's **Releases** page and use **Upload a file**, or paste a link to a firmware file under **From a link**.

**New router or new WiFi password.** On the Main screen, **hold BOOT for 1 second**. The setup network comes back on. Then repeat [steps 2–5](#step-2-join-the-devices-network-with-your-phone). (If the device can't find its WiFi for 20 seconds, it turns the setup network on by itself too.)

**Giving it to someone else.** On the settings page, open the **Device** card and tap **Factory reset** (twice to confirm). This erases your WiFi, your Claude login and your settings, so they can start at step 1.

**Unplugging it** is completely fine. It remembers everything and picks up where it left off.

---

## If something's wrong

**Start with the Connections screen** (click BOOT until it appears). It shows which part isn't working: WiFi, IP address or Claude, and why.

### The screen is blank
Try a different USB cable and charger. Some cables only charge and are fine; others are just faulty.

### My WiFi isn't in the list
- The device only sees **2.4 GHz** networks. Many routers broadcast two networks with similar names (e.g. `MyHome` and `MyHome-5G`). Pick the one **without** "5G" in it.
- If your router uses **one name for both**, that's fine: the device finds the 2.4 GHz part by itself.
- Move the device closer to the router while setting it up.

### "bad password"
Type the WiFi password again. Check capital letters, and that you've picked the right network.

### "not found"
The network name is wrong (capitals matter), it's a 5 GHz-only network, or the router is out of range.

### "weak link", or it keeps connecting and dropping
Something nearby is interfering with the device's WiFi. Common culprits are **power banks, chargers, and USB 3 hubs or drives** sitting right next to it. Move those away (even 30 cm helps), or move the device. Plugging it into a different charger often fixes it.

### "Network error", or Claude shows ✗ on the Connections screen
The device has WiFi but can't reach Claude. Check that your internet is working. It keeps retrying by itself, so give it a few minutes.

### "No token" or "Login failed"
The Claude link needs redoing. Do [step 7](#step-7-link-your-claude-account) again.

### I can't open the settings page
- Make sure your phone or computer is on the **same WiFi** as the device (not the device's setup network, and not mobile data).
- Use the **QR code** screen to get the right address.

### I forgot the settings page password
Use **Sign in with device button**. No password needed.

### Stuck on "Connecting" for ages
Unplug it for 5 seconds and plug it back in. If the settings page's **Device** card then says it restarted because of a **brownout**, use a better USB charger or cable.

### I want to start completely fresh
Settings page → **Device** card → **Factory reset**. Then start again from [step 1](#step-1-plug-it-in).

---

## Your privacy

- Your **WiFi password** and **Claude login** are stored **only on the device**. They're never sent anywhere except to your router and to Claude.
- The device only reads **percentages and reset times**. It can't see your conversations.
- The settings page only works on your home network. Visitors on your WiFi can't change anything without signing in.
- **Factory reset** erases everything.

---

## Building your own

Skip this section if you already have a finished device. Get the [parts](#parts-to-buy) and [wire them up](#wiring-4-wires) first (top of this page), then load the software:

### Loading the software

1. Install **[VS Code](https://code.visualstudio.com/)** and its **PlatformIO** extension.
2. Open the `esp32` folder of this project.
3. Plug the ESP32 in with the USB cable.
4. Click the **→ (Upload)** arrow in the blue bar at the bottom of VS Code, and wait for **SUCCESS**.

**Can't find the board?** Try another USB cable (some only charge). Some boards need a USB driver: search for **CP2102 driver** or **CH340 driver**, depending on the small chip beside the USB port. If it says "waiting for download", hold **BOOT** until uploading starts.

Then carry on from [step 1 of the setup](#step-1-plug-it-in).

---

## For developers

- [`esp32/`](esp32/): the firmware (PlatformIO, Arduino framework). See [`esp32/README.md`](esp32/README.md) for the code layout and what to change if Claude's usage data changes shape. All the Claude-specific settings are in [`esp32/include/claude_config.h`](esp32/include/claude_config.h).
- [`web/`](web/): the settings page (Vue 2). It's built into the firmware; see [`web/README.md`](web/README.md).
- Nothing personal is compiled in: WiFi, logins and the Claude account are entered on the device and stored only in its flash memory.

---

## License

**Free for personal and non-commercial use. You may not sell it.**

You're welcome to use, copy, change and share this project for personal, hobby, educational or research purposes. Selling it, or using it in a commercial product or service, isn't allowed. The exact terms are the [PolyForm Noncommercial License 1.0.0](LICENSE.md).
