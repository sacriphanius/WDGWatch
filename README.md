[![Total Visitors](https://hits.sh/gitlab.com/sacriphanius/scr-terminal.svg?label=Total%20Visitors&color=00e5ff&labelColor=00151c)](https://hits.sh/gitlab.com/sacriphanius/scr-terminal/)

# 📟 SCR Terminal (formerly WDGWatch) — LilyGO T-Watch Ultra & T-Embed CC1101 / Plus Custom Firmware

```text
===================================================
||   ___   ___  ___    _____  ___  ___  __  __   ||
||  / __| / __|| _ \  |_   _|| __|| _ \|  \/  |  ||
||  \__ \| (__ |   /    | |  | _| |   /| |\/| |  ||
||  |___/ \___||_|_\    |_|  |___||_|\\|_|  |_|  ||
===================================================
```

![Theme](https://img.shields.io/badge/Theme-Retro%20Cyan-00E5FF?style=for-the-badge&logoColor=black)
![Device](https://img.shields.io/badge/Hardware-T--Watch%20Ultra%20%7C%20T--Embed%20CC1101%20%26%20Plus-blue?style=for-the-badge)
![Purpose](https://img.shields.io/badge/Purpose-Security%20%26%20Research-red?style=for-the-badge)
![Licence](https://img.shields.io/badge/Licence-GPL--3.0-green?style=for-the-badge)
[![Total Visitors](https://hits.sh/gitlab.com/sacriphanius/scr-terminal.svg?label=Total%20Visitors&color=00e5ff&labelColor=00151c)](https://hits.sh/gitlab.com/sacriphanius/scr-terminal/)

<div align="center">

<a href="https://ko-fi.com/siberbaba" target="_blank">
  <img src="kofi.jpg" alt="Support on Ko-fi" width="650" style="max-width:100%; border-radius: 8px;" />
</a>

<br/><br/>

| 📟 DEDSEC // WEB FLASHER |
| :---: |
| **Flash or update WDGWatch firmware directly from your browser** |
| [![CONNECT & FLASH](https://img.shields.io/badge/CONNECT%20%26%20FLASH%20NOW-005f6b?style=for-the-badge&logo=esphome&logoColor=00e5ff&labelColor=00151c)](https://sacriphanius.gitlab.io/scr-terminal/) |

</div>

An advanced, feature-rich custom firmware for the **LilyGO T-Watch S3 Ultra** (ESP32-S3, 410×502 AMOLED) and **LilyGO T-Embed CC1101 & T-Embed CC1101 Plus** (ESP32-S3, 320×170 IPS, Rotary Encoder), rebranded as the **SCR Terminal**. It turns your device into a retro-cybernetic Pip-Boy terminal, serving as a tactical security research tool, a virtual pet keeper, and a companion for the **Watch Dogs Go** mesh ecosystem.

---

## 🚀 Key Features in Detail (English)

### 🆕 LilyGO T-Embed CC1101 & Plus Support (Dedicated Pip-Boy Edition)
*   **320×170 IPS Pip-Boy UI & Rotary Encoder:** High-contrast bold IPS typography, rotary encoder wheel navigation, on-screen rotary keyboard, and 5-second `BACK` button power-off.
*   **CC1101 Sub-GHz & ProtoPirate Suite:** 10-band Frequency Analyzer, Read RAW (`OOK` / `2-FSK`), Saved `.sub` browser/TX, RF Jammer, plus **ProtoPirate** vehicle keyfob decoder & rolling-code emulator (`Kia V0–V7`, `Ford`, `Fiat`, `Honda`, `Renault`, `PSA`, `VAG`, `Subaru`, `Chrysler`, `Mazda`, `KeeLoq`, `FAAC`, `Nice`, `CAME`, `Somfy`, `SecPlus`).
*   **IR Universal Remote & IR Jammer:** Built-in compressed **~2,858-signal** Flipper `.ir` database (`TV`, `Audio`, `Projectors`, `LED`, `Fans`, `AC`) with SD priority, IR Learn & Save, Saved `.ir` remotes, and 3-mode IR Jammer (`38K FLOOD`, `SWEEP 36-40K`, `NEC STORM`).
*   **PN532 NFC + BLE & PN532 Skimmer Detector:** ISO-14443A scan, NDEF, Mifare Classic dict attack, EMV reader, NTAG writer, card emulation, plus dual BLE (`HC-03/05/06/BT-05/UART`) + PN532 Skimmer Detector with RGB & buzzer alerts.
*   **WiFi + BLE Wardriving (WDGWars):** Continuous alternating Wi-Fi & BLE wardriving in the WiFi menu logging directly to SD (`/wdgwars/wardriving.csv` & `/wdgwars/ble_wardriving.csv`) for WDGWars cloud sync.
*   **Battery & Light Sleep:** `BQ27220` + `BQ25896` real LiPo voltage-curve fuel gauge, configurable `SCREEN OFF` timeout (`10s / 15s / 30s / 60s / NEVER`), ST7789 `SLPIN/SLPOUT`, and ESP32-S3 Light Sleep on battery.

### 🆕 Time Calibration, LoRa Frequency Selector & Unified Recon Radar
*   **Settings — Time Calibration & Manual Time Modal:** Added `Manual C` next to `-1 HOUR` / `+1 HOUR` with an enlarged `MANUAL TIME` popup (up/down arrows + `OK` button) and immediate `setenv("TZ")` + `PCF8563` hardware RTC sync (`hwClockWrite`) so offline time/timezone changes persist.
*   **LoRa — MeshCore & Meshtastic Frequency Selector:** Removed auto-start on menu entry; clicking **MeshCore** or **Meshtastic** opens a large frequency selector modal with region labels (`869.525 MHz (EU)`, `910.525 MHz (US)`, `906.875 MHz (US)`, AU/AS/EU433 presets) before starting.
*   **Recon — Unified Wi-Fi & BLE Signal Radar:** The Recon terminal device selector now lists both **BLE devices** and **Wi-Fi networks** (`[WIFI CHx]`), providing live RSSI, signal bar, and estimated distance tracking for Wi-Fi APs as well as BLE targets.

### 1. 🔒 Retro Boot Sequence & Gesture Lock
When the device boots, it initiates a high-fidelity **Retro Terminal Sequence** simulating:
*   RAM and ROM integrity tests.
*   Hardware peripheral discovery (NFC transceiver, LoRa transceiver, BHI260AP IMU, GPS).
*   SD card mount checks.
*   **Safety Lock:** Touchscreen swipe gestures are completely disabled during the boot animation, preventing menu access until all systems are checked and initialized.

### 2. 👾 SCR-Bit Virtual Pet (Terminal Droid)
A Tamagotchi-style virtual pet living directly on your wrist:
*   **Evolutionary Path:** Starts as a basic **Microchip** (Level 1) with gold contact pins. Upon reaching 100% XP, it evolves into an animated **Droid** (Level 2) featuring tread tracks, a flashing LED antenna, and dynamic arms.
*   **0% Background Battery Usage:** Rather than using blocking loops or CPU tasks that drain the watch battery, SCR-Bit uses **RTC Time-Delta Calculations**. When the application is closed or the watch is sleeping, parameters (Health, Energy, Cleanliness) decay mathematically based on elapsed time saved in NVS preferences.
*   **Interactive Controls / Web UI Interaction (Web UI):** 
    *   `FEED`: Injects code packets to restore energy. *(Available via Web UI)*
    *   `HEAL`: Calibrates the kernel to restore health. *(Available via Web UI)*
    *   `CLEAN`: Sweeps up wire poop scraps (`~=`) that spawn when cleanliness drops below 50%. *(Available via Web UI)*
    *   `STATUS`: Prints real-time system logs to the scrollable green terminal console at the bottom. *(Status monitored via Web UI)*

### 3. 📡 Tactical RF Jammer
Leverages the onboard SX1262 transceiver to provide RF security research tools:
*   **Locked Preset Timers:** The RF Jammer cannot be launched without first selecting a duration preset (`10s`, `20s`, `30s`, `1m`, `3m`, or `5m`) **(Web UI)**.
*   **Dynamic Countdown:** When active, the screen locks onto a glowing red warning status displaying a real-time countdown timer.

### 4. 🛜 WiFi Recon, BLE Hunting, Target Sorting & Timezone Management
*   **WiFi Sniffing & Deauth:** Scans 2.4GHz channels, lists active BSSIDs, displays RSSI, and allows targeting individual APs for authorized deauthentication or broad blackout tests **(Web UI)**.
*   **BLE Tracker & Target Auto-Sorting Engine:** Searches for nearby Bluetooth Low Energy devices and checks raw payloads and MAC suffixes to detect Meshtastic nodes (`Mesh-XXXX`, `0x6117`), Flipper Zero devices, MeshCore, Apple AirTags, SmartTags, and Cameras (GoPro, Insta360, DJI, Sony, Canon, Nikon, Fuji, Ray-Ban Meta, Tuya spy cams). Automatically prioritizes and sorts target devices to the top of scan results by RSSI. **(Web UI)**.
*   **GPS Wardriving Mode:** Automatically maps discovered Wi-Fi Access Points with real-time GPS coordinates, logging geographic location data directly to the SD card.
*   **Dynamic Timezone Configuration:** WiFi menu includes a **CLOCK** button. When connected to WiFi, users can select from 38 global cities to configure the system timezone. Timezone is persisted in NVS and automatically triggers an NTP re-sync to apply local time offset and DST rules.

### 5. 🌌 Multi-Protocol LoRa & FSK Radio Integration
The device utilizes the onboard SX1262 transceiver to interface with multiple decentralized radio networks and paging protocols:
*   **MeshCore Protocol**  
    ![MeshCore](https://img.shields.io/badge/MeshCore-00E5FF?style=for-the-badge&logo=hive&logoColor=black)  
    Operates on `869.618 MHz` (SF8 / BW62.5 / CR5) for the Watch Dogs Go mesh network. Features secure packet authentication via HMAC-SHA256 and Ed25519 signature verification. Saves session message logs directly to the SD card. Allows custom node name configuration (`lora setname <name>`) directly via the Web UI terminal.
*   **Meshtastic Protocol**  
    ![Meshtastic](https://img.shields.io/badge/Meshtastic-005f6b?style=for-the-badge&logo=esphome&logoColor=00e5ff)  
    Operates on the Standard `869.525 MHz` LongFast channel (SF11 / BW250 / CR5) for decentralized open-mesh text messaging and automatic NodeInfo network announcements. Supports custom chat alias name configurations (`lora setname <name>`).
*   **POCSAG Pager (FSK)**  
    ![POCSAG Pager](https://img.shields.io/badge/POCSAG_Pager-00E5FF?style=for-the-badge&logo=pagerduty&logoColor=black)  
    Configurable RIC pager transmission (default `439.9875 MHz` FSK) with ASCII encoding. Tap the RIC code box in the "Other Devices" menu to dynamically input target RIC pager addresses.
*   **Bruce Firmware Chat (FSK)**  
    ![Bruce Firmware](https://img.shields.io/badge/Bruce_Firmware-005f6b?style=for-the-badge&logo=gitbook&logoColor=00e5ff)  
    FSK compatibility with Bruce firmware LORA chat devices, running on selected presets (`433.920 MHz`, `868.000 MHz`, `915.000 MHz`). Supports setting custom screen chat alias names (`lora setname <name>`).
*   **LoRa Web & Watch Terminal UI:** Includes a dynamic, 4-direction scrollable console terminal logging incoming messages across all networks in real-time, with automated session-specific logging to the SD card (`/lora/`).

### 6. 🏷️ NFC Scan, Save, Emulation, Dict Attack, EMV Reader & Tag Writer
*   **NFC Scan:** Reads ISO-14443A HF tags and NDEF payloads via the ST25R3916 chip **(Web UI)**.
*   **NFC Save & Export:** Saves scanned tag metadata to SD card, exports tags to Flipper Zero compatible `.nfc` format, and allows downloading saved tag files as Base64 **(Web UI)**.
*   **NFC Emulation:** Emulates saved card profiles through the ST25R3916 transceiver.
*   **NFC Tag Writer (NTAG213 / 215 / 216 / Ultralight):** Writes compiled NDEF payloads (vCard Contact Cards, Web URLs, WiFi, Phone, SMS, Plain Text) directly to physical blank NFC stickers and cards via `0xA2` page-by-page writing commands with real-time UI progress.
*   **Mifare Classic Dictionary Attack:** Attempts to crack and dump Mifare Classic sector data using a combination of default system keys and custom keys loaded from the SD card.
*   **EMV Contactless Reader:** Reads contactless credit/debit cards using raw APDU transceive sequences, extracting the PAN (masked card number), expiry date, card brand (Visa, Mastercard, Troy, etc.), and cardholder name.
*   **Live NFC Spectrum Monitor & Skimmer Detector:** Continuous 400ms interval LVGL timer for real-time RF field surveillance, dynamic scan counters, interactive START/STOP toggle workflow, and visual field intensity indicators for active skimmer threat hunting.
*   **Stabilized RFAL Layer:** Features synchronized RFAL state discovery cycles and increased LDO/crystal oscillators startup delays (50ms) for maximum hardware stability.

### 7. ⌨️ HID Controller (BadUSB, BadBLE, Air Mouse)
*   **BadUSB & BadBLE:** Emulates a keyboard/mouse over wired USB or wireless BLE HID.
*   **Web UI DuckyScript Editor & Exfiltration Tool (Web UI):**
    *   List and load `.txt`/`.duck` scripts from the SD card `/badusb` directory **(Web UI)**.
    *   Edit scripts directly inside the web interface and save them back to SD **(Web UI)**.
    *   Send and execute instant DuckyScript payloads over USB or BLE **(Web UI)**.
    *   **Bidirectional File exfiltration:** Includes endpoints for fetching files from target host systems to save on the watch's microSD card `/exfil` directory (`/api/sd/upload`), and sending tools or payloads from the watch's microSD directly to target hosts (`/api/sd/download`). Features a 4-second auto-dimming UI overlay popup displaying transfer progress ("UPLOAD: emre.txt", "GET: emre.txt").
*   **Bilingual Keyboard Layouts (Web UI):** Support for 13 keyboard layouts (US, TR, DE, FR, etc.) dynamically selectable via the layout modal **(Web UI)**.
*   **Air Mouse:** Controls mouse cursor using built-in IMU sensor movements. Watch screen provides Left Click, Right Click, and touch-sensitive Scroll wheel.
*   **BADLoRa (Long-Range Mesh HID Remote Trigger):**
    *   **Over-The-Air Long-Range Execution:** Allows remote execution of BadUSB DuckyScript payloads from **miles away** across decentralized Meshtastic LoRa mesh networks without internet or cellular connectivity.
    *   **Standby & Background Operation:** Standby mode keeps the radio off until activated via **`TOGGLE BADLoRa TRIGGER`** in the **RF** app. Once toggled ON, the watch continuously listens for encrypted Direct Messages in the background even when navigating menus or returning to the watchface.
    *   **PIN Authentication & DM Isolation:** Features PIN protection (default: `7392`) and DM targeting (`hid_trigger_dm_only = true`) to prevent unauthorized broadcasts from triggering payloads.
    *   **Dynamic International Keyboard Layout Support:** Seamlessly switch host keyboard layout on-the-fly directly within the LoRa DM payload string (e.g. `TR`, `US`, `DE`, `FR`, `UK`, `ES`).
    *   **Remote Command Syntax:**
        *   `!run 7392 [LAYOUT] <script.txt>` — Run SD card DuckyScript payload (e.g., `!run 7392 TR Terminal.txt`).
        *   `!cmd 7392 [LAYOUT] <duckyscript>` — Run raw instant DuckyScript payload (e.g., `!cmd 7392 DE STRING hello\nENTER`).
        *   `!type 7392 [LAYOUT] <text>` — Send instant typed text payload (e.g., `!type 7392 TR powershell`).
*   **Smart USB/HID Lifecycle Management:** Automatically disconnects/restores USB CDC serial port (`/dev/ttyACM0`) when toggling HID services to prevent connection hangs.

### 8. 🎤 Audio Recorder (Mic to SD)
*   **Voice Sniffing & Audio Capturing:** Integrated directly into the **Recon** suite, allowing users to record ambient environment audio directly via the watch's built-in PDM microphone.
*   **Structured SD Card Storage:** Automatically creates a `/rec` directory on the SD card if it does not exist, naming recorded files sequentially as `recrd_1.wav`, `recrd_2.wav`, `recrd_3.wav`, etc.
*   **Hardware Integrity Protection:** Uses clean I2S lifecycle hooks (`i2s_driver_uninstall`) before and after recording to eliminate pin-sharing and hardware bus lockups with other audio features.

### 9. ✈️ ADS-B Flight Radar (Live Aircraft Tracking)
A real-time aircraft surveillance panel powered by the public [adsb.fi](https://api.adsb.fi) API:
*   **Live Flight List:** When connected to WiFi, the Recon menu's **ADSB** button fetches all aircraft currently visible within a configurable radius (default: 150 km) of the device's GPS coordinates.
*   **Rich Telemetry:** Displays ICAO hex code, callsign, altitude (ft), ground speed (kt), heading (°), vertical rate (fpm), and squawk code for each aircraft.
*   **Route Lookup:** Tap any aircraft to perform an asynchronous route lookup, displaying the origin and destination airport IATA codes directly on the watch screen.
*   **Auto-Refresh:** The panel automatically refreshes every 30 seconds while open.
*   **Offline Graceful Degradation:** If GPS has no fix or WiFi is unavailable, the panel displays a clear error status instead of crashing.

### 10. 🦋 Bit-Gotchi Recon Agent (Passive Handshake Hunter)
The SCR-Bit virtual pet evolves into an autonomous cyber-recon agent via the **Politician** passive capture engine:
*   **Passive EAPOL/PMKID Capture:** Activating **BIT-GOTCHI** mode enables autonomous channel hopping and WPA handshake capture without sending any deauth frames. All captured handshakes are saved as `.pcap` files inside a `/bit` directory on the SD card.
*   **SD Log Loot Modal:** A dedicated **SD LOG LOOT** button (below the console) opens an on-device file browser listing all captured `.pcap` files with their sizes.
*   **Butterfly Catch Animation:** When a new handshake is captured, the pet displays a butterfly net animation (`Ƹ̵̡Ӝ̵̨̄Ʒ 🕸️`) for 3 seconds, gains +15 Energy and +25 XP, triggers haptic feedback, and auto-saves state to NVS.
*   **Detective Hat Overlay:** The pet wears a `🎩` detective hat while BIT-GOTCHI mode is active — it disappears when the mode is turned off.
*   **Achievement Badge System (persistent via NVS):**
    *   `🐾 First Step` — Unlocked on the first captured handshake.
    *   `🕵️ Silent Detective` — Unlocked after 5 total captures.
    *   `🏹 PMKID Hunter` — Unlocked when a PMKID packet is captured.
*   **Badge Display:** Pressing the **STATUS** button prints the pet's level, XP, health, and all unlocked badges to the terminal console.

### 11. 📟 Responsive Web UI & CLI Terminal
<table>
  <tr>
    <td width="40%"><img src="cli.png" alt="SCR Terminal Web UI" width="100%"></td>
    <td width="60%" valign="top">
      The watch features an integrated Web Server allowing you to control and interact with the SCR Terminal remotely from any browser.
      <br/><br/>
      <b>How to Connect:</b>
      <ol>
        <li>Open the <b>WiFi / WEB</b> app on the watch screen.</li>
        <li>Tap the <b>WEB SERVER ON / OFF</b> button to turn the web server ON.</li>
        <li>Connect your computer or smartphone to the WiFi Access Point:
          <ul>
            <li><b>SSID:</b> <code>SCR Terminal</code></li>
            <li><b>Password:</b> <code>pip12345</code></li>
          </ul>
        </li>
        <li>Open your browser and navigate to: <b><code>http://192.168.4.1</code></b></li>
      </ol>
      <b>Web UI Enhancements:</b>
      <ul>
        <li><b>Full-Viewport Responsive Layout:</b> Re-engineered CSS using flexbox, allowing the Terminal, SD File Browser, and Nano Editor to occupy 100% height of your browser window.</li>
        <li><b>Retro CLI Solid Blinking Cursor:</b> Custom simulated blinking solid box cursor following retro green terminal UX.</li>
        <li><b>Automated Scan Output:</b> WiFi/BLE scans automatically dump formatted results directly to your terminal session when completed.</li>
        <li><b>Flipper Zero Identification:</b> BLE scan automatically tags active Flipper Zero devices with a <code>[FLIPPER]</code> label.</li>
      </ul>
    </td>
  </tr>
</table>

#### 💻 Web UI Terminal Commands:
*   **Global Utilities:** `help`, `clear`, `exit`, `sysinfo`, `status`, `brightness <10-255>`, `haptic`, `reboot`, `watchface`
*   **Shortcut Aliases:** 
    *   `wifi scan` or `scan wifi` or `wifi` -> Trigger background WiFi AP scanning.
    *   `ble scan [sec]` or `scan ble` or `ble` -> Trigger BLE device scanning (default 10s).
    *   `results` or `scan results` or `wifi results` -> List last discovered APs and BLE devices.
*   **Recon Sub-commands:**
    *   `recon wifi` / `recon ble [seconds]` / `recon stop` / `recon results`
    *   `deauth <bssid> <ch>` -> Targeted deauthentication attack.
    *   `blackout` -> Deauth attack all discovered APs.
    *   `sniffer <ch>` / `sniffer stop` -> Capture raw frames on channel.
    *   `deauth detect` -> Monitor for incoming deauth management frame attacks.
    *   `eviltwin <ssid> [ch]` / `eviltwin stop` -> Launch Evil Twin captive portal.
    *   `arp scan` / `arp results` -> Map active hosts in local subnet.
    *   `ipsniff <ip>` / `ipsniff results` -> Perform network traffic analysis.
    *   `beaconspam <ssids>` / `beaconspam stop` -> Flood area with fake SSIDs.
    *   `adsb start <lat> <lon>` / `adsb status` -> Track local aircraft.
    *   `ip_trc <target>` / `recon ip_trc <target>` -> Perform DNS resolution, Geo-IP lookup, and port scan. Logs auto-saved to SD card `/iptracer/tracing_X.csv`.
    *   `wardriving start` / `wardriving stop` / `gps status` -> Enable or disable GPS wardriving AP logging.
*   **HID & AirMouse:**
    *   `airmouse start` / `airmouse stop` / `airmouse cal` -> Control mouse cursor using built-in IMU sensor.
    *   `media <vol_up|vol_down|screenshot>` -> Send HID multimedia key signals.
*   **LoRa & Radio:**
    *   `lora start [0:Mesh, 1:Meshtastic, 2:POCSAG, 3:Bruce]` / `lora stop` / `lora send <msg>`
    *   `lora history` -> Show last 20 received mesh/chat messages.
    *   `lora setname <name>` / `lora setfreq <mhz>` / `lora setric <ric>`
*   **NFC Transceiver:**
    *   `nfc scan` / `nfc stop` / `nfc save` / `nfc list` / `nfc emulate` / `nfc delete <idx>`
*   **RF Sub-GHz:**
    *   `rf jam <freq_hz> [seconds]` / `rf stop` / `rf status`
*   **SD File System:**
    *   `ls` / `cd <dir>` / `mkdir <name>` / `rm <path>` / `mv <src> <dst>` / `cp <src> <dst>`
    *   `cat <file>` / `write <file> <text>` / `nano <file>` / `upload` / `download`

### 12. 🎨 Dynamic Pip-Boy Theme Engine
*   **Global Styling:** A centralized theme engine that dynamically updates all UI elements (borders, buttons, status indicators, keyboards) across the system.
*   **Real-time Recoloring:** Switching themes (e.g., from Cyan to Green or Amber) instantly forces an in-memory rebuild of active views, applying the new aesthetic without requiring a device reboot.
*   **Persistent Customization:** User theme preferences are saved to NVS and applied automatically upon startup.
*   **Watchface Visual Enhancements:** Real-time CPU/Internal temperature rendering (in °C) across all watchface layouts (Pip-Boy, Minimal, Analog), and an updated rounded-border visual active/inactive alarm indicator.

### 13. 💡 Utility Tools (Flashlight, Stopwatch, Timer)
*   **Flashlight:** Multi-state emergency light toggle (Steady white light at max brightness, SOS Morse code flashing mode, and Off).
*   **Ultrasonic Animal Repellent:** Direct I2S high-frequency sweeps (19,000 Hz to 21,800 Hz) using the watch's onboard speaker. Provides a non-lethal, variable deterrent for dogs, cats, and pests in close proximity while remaining silent to most humans.
*   **Chronograph Suite:** Includes a high-precision Stopwatch and a programmable Countdown Timer with predefined presets and haptic alarm feedback.
*   **LED Signage Controller:** Dedicated full-screen, ergonomically optimized keyboard mode for typing and broadcasting messages to external LED displays over WiFi.

### 14. 🕵️‍♂️ BLE Whisper Pair Auditor
*   **Vulnerability Testing:** A specialized BLE auditing tool designed to test nearby Bluetooth devices for pairing vulnerabilities (KBP characteristic on `0xFE2C` FP service).
*   **Active Interaction:** Automatically connects to selected targets, attempts characteristic discovery, and listens for unauthorized notification streams, flagging devices as `[VULNERABLE]` or `[SAFE]`.
*   **Audit Logging:** Logs all interaction attempts and outcomes directly to the SD card under `/whisper/audit_log.json` for later analysis.

### 15. 📡 Wi-Fi CSI Human Radar (13-Channel Motion Detection & Active Probe Pinging)
*   **Real-time Signal Analysis:** Sniffs Wi-Fi Channel State Information (CSI) across 64 subcarriers to analyze amplitude variations and detect human presence and movement.
*   **13-Channel Passive Scan & State Recovery:** Automatically sweeps across all 13 2.4GHz Wi-Fi channels in passive scan mode with pre-scan promiscuous state reset & channel state recovery to prevent Wi-Fi radio locks.
*   **Active 33Hz Probe Frame Injection:** Emits high-rate 802.11 Probe Requests to actively trigger ACK responses from surrounding APs, maintaining continuous, high-speed packet capture even in completely idle wireless environments on battery power.
*   **Battery Power & Sensitivity Optimization:** Automatically forces maximum RF transmit power (19.5 dBm) and sets calibrated subcarrier sensitivity thresholds (0.4f) for enhanced range and battery reliability.
*   **Centered Radar UI:** Displays a dynamically expanding/contracting multi-ring sonar wave radar aligned precisely to the round AMOLED layout.
*   **Interactive Navigation:** Seamlessly accessible via a dedicated "HUMAN RADAR" button in the Sensor App menu.

### 16. 🧭 Premium Chronograph Watchface
An Apple Watch-inspired Chronograph watchface designed with premium retro-cybernetic aesthetics:
*   **Bordered Outlined Hands:** Multi-layered hour and minute hands with border colors for high contrast and pixel-perfect legibility.
*   **Dual Sub-Dials:** Top chronograph minute counter (0-30m) and bottom real-time sweep seconds counter (0-60s) with high-precision line drawing.
*   **Dual Bordered Complications:** High-contrast date box at 3 o'clock and real-time system/weather temperature (°C) box at 9 o'clock.
*   **Dynamic Date Header:** A fully textual top horizontal date displaying weekday, month, and year dynamically (e.g. `THU, JULY 2026`).
*   **Contextual Status Slots:** Dynamic battery percentage with charging animation on the bottom-left, and dynamic active service indicator (WiFi, BLE, GPS, LoRa, Bitgotchi, Voice Recording) on the bottom-right.
*   **Clean Alarm Button:** Text-only alarm toggle button at the top-right.

### 17. 📡 Deauth Radar & Active Deauth Shield
A full-screen forensic Wi-Fi Deauthentication analyzer and defensive posture integrated into the Recon suite:
*   **Sonar Radar Sweep:** Real-time visual sonar sweep showing relative signal strength and distance of detected attackers.
*   **13-Channel Equalizer:** A visual spectrum bar equalizer representing traffic volume across all 2.4GHz channels.
*   **Forensic Terminal Log:** A real-time terminal window outputting attacker MAC addresses, burst packets count, OUI vendor data, and estimated proximity.
*   **Active Deauth Shield:** Touch-enabled **SHIELD** mode that actively detects incoming deauthentication/disassociation management attacks and immediately responds with high-priority Re-Authentication and Re-Association frames to maintain client connectivity and mitigate disruption.

### 18. ⚔️ ARP Man-in-the-Middle (MitM) & Group Block
An advanced network security auditing tool built into the Recon suite:
*   **Gateway & Victim Autodetect:** Tapping any active host in the ARP Scan results automatically launches the MitM overlay. It automatically detects the Gateway IP and retrieves the Gateway MAC from cache.
*   **Bidirectional Poisoning:** Executes active ARP spoofing between the victim and gateway to route transit traffic through the device.
*   **Group Block UI:** A dedicated `lv_list` interface enabling batch selection of multiple local subnet clients to simulate mass isolation/disconnection testing.
*   **Real-time Traffic Logger:** Displays live packet transmission statistics and logs decoded transit protocols (HTTP, DNS, TLS, etc.) on the watch screen.

### 19. 🏃‍♂️ Striker Digital Watchface
A sports-inspired digital watchface layout:
*   **Target Step Arc:** Features a circular step counter progress arc displaying progress toward daily goals.
*   **Integrated Shortcuts:** Embedded touch controls to launch the Stopwatch and Alarm applications directly from the watch face.
*   **Dynamic Alarm Status:** The alarm button border colors change dynamically based on active/inactive alarm status.

### 20. 🧘 Relaxation Breathing Assistant
Helps reduce stress and improve focus through guide-led deep breathing modes:
*   **Three Classic Modes:** Supports **Box Breathing** (4s inhale, 4s hold, 4s exhale, 4s hold), **Sleep Breathing (4-7-8)** (4s inhale, 7s hold, 8s exhale), and **Equal Breathing** (5s inhale, 5s exhale).
*   **Dynamic Visual Guide:** Displays a pulsing centered breathing dot that dynamically expands during inhalation, holds size, and contracts during exhalation, styled with the active theme colors.
*   **Haptic Cues & Interactive UI:** Tap the **MODE** button to cycle breathing patterns, with real-time countdown timer display.

### 21. ⚙️ System Settings & Preferences Management
A dedicated configuration manager for watch behavior and hardware control:
*   **Persistent Configuration:** Commits changes to NVS flash memory using the ESP32 Preferences library (automatically loaded on boot).
*   **System Calibrations:** Direct sliders for AMOLED brightness (10-255) and speaker volume (0-100), along with a toggle for haptic feedback.
*   **Hardware RTC Synchronization:** Synchronizes system time with the hardware RTC chip (PCF8563) on alarm dismissals and periodically every 30 seconds to guarantee sub-second accuracy across power states.
*   **Time & Date Calibration:** Manual timezone offset adjustments (+1/-1 Hour) to sync the system clock in real-time.
*   **Multi-Color Palette Theme Switcher:** Instantly switches between 5 retro-cybernetic themes (Cyan, Green, Amber, Red, Blue) using LVGL styling, without requiring a device reboot.
*   **Save & Quit Mechanism:** Touch gestures are disabled on the Settings screen to prevent accidental exits. Users must tap the dedicated "SAVE & QUIT" button to store settings to NVS and return to the main watchface.
*   **Hardware Telemetry Panel:** Real-time monitoring of free RAM (Heap), PSRAM utilization, battery voltage (V) and percentage (%), and system uptime.

### 22. 📷 QR Code Generator
A fully integrated on-device QR code generator with Pip-Boy aesthetics and NFC deep-link capability:
*   **Instant QR Rendering:** Type any text or URL using the built-in Pip-Boy styled virtual keyboard and instantly generate a live QR code rendered directly on the AMOLED display.
*   **SD Card Persistence & Custom Filename Prompt:** Prompts for custom file names when saving QR payloads to the `/qr/` directory on the SD card as `.txt` files for later recall.
*   **QR History Browser:** A dedicated history view lists all previously saved QR entries loaded from the SD card, allowing one-tap re-generation of any past QR code without re-typing.
*   **NFC Deep-Link (QR → NFC Emulation):** Tapping the **NFC** button on the QR view instantly injects the current QR payload as a live NDEF tag via `nfc_svc_add_ndef_tag` and deep-links directly into the NFC Emulation screen — enabling rapid contactless sharing of any QR content without additional configuration.
*   **Theme-Aware Rendering:** QR module colors dynamically follow the active Pip-Boy theme (dark/light cell colors match the global color palette).

### 23. 🌐 WatchDogs Go (WDGWars) Cloud Sync — Ecosystem Cloud Connectivity
Seamlessly connect your SCR Terminal to the **WatchDogs Go (WDGWars) Cloud Infrastructure**:
*   **Automated Cloud Telemetry & Recon Sync:** Upload discovered WiFi networks, wardriving GPS logs, BLE tracker logs, captured ADS-B aircraft data, and cyber operative stats directly to the global WDGWars profile API (`api.watchdogsgo.com`).
*   **Interactive On-Device Progress Modal:** Dedicated synchronization popup providing real-time "Uploading CSV...", "Syncing Profile..." terminal logs, progress bars, and an immediate visual refresh of operative stats on the watch screen.
*   **API & Command Suite:** Trigger instant cloud sync via touch UI modal, Web CLI (`wars_sync`), or Nordic UART BLE JSON API (`wars_sync`).

---

## 📊 Feature Matrix (English)

| Feature | T-Watch Ultra | T-Embed CC1101 & Plus | Web UI | BLE API | Notes / Status |
| :--- | :---: | :---: | :---: | :---: | :--- |
| 🕰️ **Watchface + System Info** | 🟢 Yes | 🟢 Yes | 🟢 Yes | `status` | Pip-Boy / Chronograph / Striker |
| 📳 **Haptic / Buzzer Feedback** | 🟢 Yes (DRV2605) | 🟢 Yes (I2S Buzzer) | 🟢 Yes | `haptic` | Stable |
| ☀️ **Brightness & Screen Off Timer** | 🟢 Yes (AMOLED) | 🟢 Yes (IPS + Light Sleep) | 🟢 Yes | `brightness` | `10s / 15s / 30s / 60s / NEVER` |
| 🧭 **Compass (BHI260AP Vector)** | 🟢 Yes | 🔴 No | 🔴 No | `compass` | T-Watch Ultra IMU |
| 📍 **GPS Location & Sats** | 🟢 Yes | 🔴 No | 🟢 Yes | `gps_on/off` | T-Watch Ultra GPS |
| 📶 **WiFi Recon (2.4GHz Scan)** | 🟢 Yes | 🟢 Yes | 🟢 Yes | `recon_wifi` | Stable |
| 🛜 **BLE Recon + Target Auto-Sort** | 🟢 Yes | 🟢 Yes | 🟢 Yes | `recon_ble` | Flipper/Mesh/AirTag/Cam |
| 🚗 **WiFi + BLE Wardriving (WDGWars)** | 🟢 GPS | 🟢 WiFi+BLE | 🟢 Yes | `gps_wardriving_start` | Logs to SD for WDGWars |
| ⚡ **WiFi Deauth Targeted/Blackout** | 🟢 Yes | 🟢 Yes | 🟢 Yes | `recon_deauth` | Working |
| 🛡️ **Active Deauth Shield** | 🟢 Yes | 🟢 Yes | 🔴 No | — | Active Defense |
| 🕵️ **Packet Sniffer & Detect** | 🟢 Yes | 🟢 Yes | 🟢 Yes | `sniffer_start` | Passive |
| 🛜 **SSID Beacon Spoofer** | 🟢 Yes | 🟢 Yes | 🔴 No | — | Up to 15 SSIDs |
| 😈 **Evil Twin AP Creator** | 🟢 Yes | 🟢 Yes | 🟢 Yes | `evil_twin` | Captive Portal |
| 🏷️ **NFC Scan / Save / Emulate / Write** | 🟢 ST25R3916 | 🟢 PN532 | 🟢 Yes | `nfc_scan` | NTAG21x / Mifare Dict / EMV |
| 🔍 **Skimmer Detector** | 🟢 13.56MHz RF | 🟢 BLE + PN532 | 🔴 No | — | HC-03/05/06/UART + NFC |
| 📡 **CC1101 Sub-GHz Analyzer / RAW / `.sub`** | 🔴 No | 🟢 Yes (CC1101) | 🔴 No | — | 315 / 433 / 868 / 915 MHz |
| 🏴‍☠️ **ProtoPirate (Decode + Emulate)** | 🔴 No | 🟢 Yes (CC1101) | 🔴 No | — | 27+ Vehicle & Rolling Protocols |
| 📻 **RF Jammer + Countdown** | 🟢 SX1262 | 🟢 CC1101 | 🟢 Yes | `rf_status` | Timer-Locked |
| 📺 **IR Universal Remote + IR Jammer** | 🔴 No | 🟢 Yes (~2,858 codes) | 🔴 No | — | Embedded Flipper DB + Learn |
| 🌌 **LoRa MeshCore / Meshtastic / POCSAG / Bruce** | 🟢 SX1262 | 🔴 No | 🟢 Yes | `lora_send` | Multi-Region Selector |
| 🌐 **WDGWars Cloud Sync (WatchDogs Go)** | 🟢 Yes | 🟢 Yes | 🟢 Yes | `wars_sync` | Live Cloud API |
| 👾 **SCR-Bit Virtual Pet + Bit-Gotchi** | 🟢 Yes | 🟢 Yes | 🟢 Yes | `pet_status` | PCAP → `/bit` on SD |
| ⌨️ **BadUSB / BadBLE Keyboard** | 🟢 Yes | 🟢 Yes | 🟢 Yes | `hid_status` | 13 Layouts |
| 🖱️ **Air Mouse (IMU Gyro)** | 🟢 Yes | 🔴 No | 🔴 No | — | T-Watch Ultra IMU |
| ✈️ **ADS-B Flight Radar (Live)** | 🟢 Yes | 🔴 No | 🔴 No | — | T-Watch Ultra |
| 🚨 **Anti-Thief Alarm** | 🟢 Yes | 🔴 No | 🔴 No | — | T-Watch Ultra IMU |
| 🎤 **Audio Recorder (Mic to SD)** | 🟢 Yes | 🟢 Yes | 🔴 No | — | 16kHz 16-bit Mono |
| 🎨 **Dynamic Theme Engine** | 🟢 Yes | 🟢 Yes | 🟢 Yes | `theme` | Cyan / Green / Amber / Red / Blue |
| 💡 **Flashlight / Repellent / Timers** | 🟢 Yes | 🟢 Yes (RGB Ring) | 🔴 No | — | Haptic / Buzzer Alarms |
| 🕵️‍♂️ **BLE Whisper Pair Auditor** | 🟢 Yes | 🟢 Yes | 🔴 No | — | Vulnerability Testing |
| 📡 **Wi-Fi CSI Human Radar** | 🟢 Yes | 🟢 Yes | 🔴 No | — | 13-Ch Passive + 33Hz Probe |
| ⚔️ **ARP MitM & Group Block** | 🟢 Yes | 🟢 Yes | 🔴 No | — | Active Spoofing |
| 🧘 **Relaxation Breathing Assistant** | 🟢 Yes | 🟢 Yes | 🔴 No | — | Stable |
| ⚙️ **System Settings & Info** | 🟢 Yes | 🟢 Yes | 🟢 Yes | `brightness` / `haptic` | NVS + RTC Saved |
| 📷 **QR Code Generator** | 🟢 Yes | 🟢 Yes | 🔴 No | — | Custom Prompt + SD + NFC |

---

## ⚙️ Hardware Specifications (English)

### LilyGO T-Watch S3 Ultra
*   **SoC:** ESP32-S3 (8MB PSRAM, 16MB Flash)
*   **Display:** 1.96-inch Touch AMOLED (410×502)
*   **NFC:** ST25R3916 HF transceiver
*   **Sub-GHz RF:** SX1262 LoRa @ 868 / 915 MHz
*   **Sensors:** BHI260AP Smart IMU + GPS module
*   **Haptics & Power:** LRA motor (DRV2605), Li-Ion Battery & AXP2101 PMU

### LilyGO T-Embed CC1101 & T-Embed CC1101 Plus
*   **SoC:** ESP32-S3 (8MB PSRAM, 16MB Flash)
*   **Display & Input:** 1.9-inch IPS TFT (320×170 ST7789) + Rotary Encoder + Back Button
*   **Sub-GHz RF:** CC1101 (315 / 433 / 868 / 915 MHz, built-in antenna switch)
*   **NFC:** PN532 13.56 MHz HF transceiver
*   **Infrared & Audio & RGB:** IR TX/RX, MAX98357A I2S Speaker, 8× WS2812B RGB Ring
*   **Power:** Li-Po Battery, BQ27220 Fuel Gauge & BQ25896 Charger

---

## 🛠️ Build & Flash Instructions (English)

Ensure you have **PlatformIO** installed (VSCode extension or CLI).

```bash
# Clone the repository
git clone https://github.com/sacriphanius/WDGWatch.git
cd WDGWatch

# Setup WiFi Credentials (Optional)
# Copy src/wifi_config.example.h to src/wifi_config.h and fill SSID/Passwords

# Build & upload for LilyGO T-Watch Ultra
pio run -e twatch-ultra --target upload --upload-port /dev/ttyACM0

# Build & upload for LilyGO T-Embed CC1101 / Plus
pio run -e t-embed-cc1101 --target upload --upload-port /dev/ttyACM0

# Start serial monitor
pio device monitor --baud 115200
```

### 📦 M5Launcher build

To produce an app image for [bmorcelli's Launcher](https://github.com/bmorcelli/Launcher)
(M5Launcher), build the dedicated environment:

```bash
pio run -e twatch-ultra-m5launcher
```

This emits a **plain app image** (not a merged/factory image) and, via
`tools/package_m5launcher.py`, copies it to
`firmware/SCR_Terminal_M5Launcher_v<version>.bin`. Load that single file onto
M5Launcher (SD card, WebUI upload, or a Favorites URL) — M5Launcher supplies
its own bootloader and partition table and boots the app from an OTA slot.

Notes:
* The version string (`FW_VERSION` in `src/config.h`, the single source of
  truth) is tagged `-m5launcher` in this build, e.g. `v2.7.1-m5launcher`.
* This build skips LilyGoLib's internal FATFS init (`NO_INIT_FATFS`) so it boots
  reliably regardless of M5Launcher's flash layout. User data still uses the
  physical **microSD** card. If your workflow relies on an on-flash FAT data
  partition, ensure M5Launcher provisions one labelled `ffat`.
* Do **not** load the merged `firmware/*.factory.bin` into M5Launcher — that
  image contains its own bootloader/partition table and is for standalone
  USB flashing / the web flasher only.

---

## 🔌 Unified JSON Command API Reference (English)

Both BLE Nordic UART and HTTP `POST /api/cmd` accept single-line, `\n` (newline / LF) terminated JSON objects. Below is the complete catalog of all commands supported by the SCR Terminal firmware.

### 1. ⚙️ System Commands
*   **System Status (`status`):** `{"cmd":"status"}`
    *   *Response:* `{"type":"status","time":"12:34:56","date":"2026-06-08","bat":92,"bat_v":4.15,"charging":false,"ntp":true,"heap":185,"lora":false,"nfc":false}`
*   **Version Info (`version`):** `{"cmd":"version"}`
*   **Haptic Test (`haptic`):** `{"cmd":"haptic"}`
*   **Set Brightness (`brightness`):** `{"cmd":"brightness", "params":{"v":150}}` (v: 10 - 255)
*   **Cycle Watchface (`watchface`):** `{"cmd":"watchface", "params":{"style":"next"}}` (style: `"next"` or `"prev"`)
*   **Reboot Device (`reboot`):** `{"cmd":"reboot"}`
*   **Compass Data (`compass`):** `{"cmd":"compass"}`
*   **Enable GPS (`gps_on`):** `{"cmd":"gps_on"}`
*   **Disable GPS (`gps_off`):** `{"cmd":"gps_off"}`
*   **Start Wardriving (`gps_wardriving_start`):** `{"cmd":"gps_wardriving_start"}`
*   **Stop Wardriving (`gps_wardriving_stop`):** `{"cmd":"gps_wardriving_stop"}`
*   **GPS Wardriving Status (`gps_status`):** `{"cmd":"gps_status"}`
*   **Sensor Telemetry (`sensor_data`):** `{"cmd":"sensor_data"}`

### 2. 👾 SCR-Bit Pet Commands
*   **Get Pet Stats (`pet_status`):** `{"cmd":"pet_status"}`
    *   *Response:* `{"type":"pet_status","level":2,"xp":45,"energy":80,"health":95,"cleanliness":70,"poops":1}`
*   **Feed Pet (`pet_feed`):** `{"cmd":"pet_feed"}`
*   **Heal Pet (`pet_heal`):** `{"cmd":"pet_heal"}`
*   **Clean Cage (`pet_clean`):** `{"cmd":"pet_clean"}`

### 3. 📻 Sub-GHz RF Commands
*   **Start Jammer (`rf_jammer_start`):** `{"cmd":"rf_jammer_start", "params":{"freq":433920000, "duration":10}}` (freq in Hz, optional duration in seconds)
*   **Stop Jammer (`rf_jammer_stop`):** `{"cmd":"rf_jammer_stop"}`
*   **RF Status (`rf_status`):** `{"cmd":"rf_status"}`
    *   *Response:* `{"type":"rf_status","active":false,"freq":433920000}`

### 4. ⌨️ BLE & USB HID Keyboard Commands
*   **Start HID (`hid_start`):** `{"cmd":"hid_start"}`
*   **Stop HID (`hid_stop`):** `{"cmd":"hid_stop"}`
*   **Run DuckyScript (`hid_run_script`):** `{"cmd":"hid_run_script", "params":{"path":"pay.txt","ble":true,"layout":"US"}}`
*   **Run Instant DuckyScript (`hid_run_instant`):** `{"cmd":"hid_run_instant", "params":{"script":"GUI r\nDELAY 500\nSTRING notepad.exe\nENTER","ble":true,"layout":"TR"}}`
*   **Set Keyboard Layout (`hid_set_layout`):** `{"cmd":"hid_set_layout", "params":{"layout":"TR"}}`
*   **List Script Files (`hid_list_scripts`):** `{"cmd":"hid_list_scripts"}`
*   **Abort Script (`hid_abort_script`):** `{"cmd":"hid_abort_script"}`
*   **Save Script (`hid_save_script`):** `{"cmd":"hid_save_script", "params":{"path":"pay.txt","content":"STRING hello"}}`
*   **Read Script (`hid_read_script`):** `{"cmd":"hid_read_script", "params":{"path":"pay.txt"}}`
*   **Get HID Status (`hid_status`):** `{"cmd":"hid_status"}`
*   **Start AirMouse (`hid_airmouse_start`):** `{"cmd":"hid_airmouse_start"}`
*   **Stop AirMouse (`hid_airmouse_stop`):** `{"cmd":"hid_airmouse_stop"}`
*   **Calibrate AirMouse (`hid_airmouse_calibrate`):** `{"cmd":"hid_airmouse_calibrate"}`
*   **Media Key Control (`hid_media`):** `{"cmd":"hid_media", "params":{"action":"vol_up"}}` (action: `"vol_up"`, `"vol_down"`, `"screenshot"`)
*   **Mouse Click (`hid_mouse_click`):** `{"cmd":"hid_mouse_click", "params":{"buttons":1}}`
*   **Mouse Scroll (`hid_mouse_scroll`):** `{"cmd":"hid_mouse_scroll", "params":{"wheel":-1}}`

### 5. 🏷️ HF NFC Transceiver Commands
*   **Start NFC Scan (`nfc_scan`):** `{"cmd":"nfc_scan"}`
*   **Stop NFC Scan (`nfc_stop`):** `{"cmd":"nfc_stop"}`
*   **Save Tag (`nfc_save`):** `{"cmd":"nfc_save"}`
*   **List Tags (`nfc_list`):** `{"cmd":"nfc_list"}`
*   **Select Next Tag (`nfc_select_next`):** `{"cmd":"nfc_select_next"}`
*   **NFC Status (`nfc_status`):** `{"cmd":"nfc_status"}`
*   **Delete Tag (`nfc_delete`):** `{"cmd":"nfc_delete", "params":{"idx":0}}`
*   **Download Tag (`nfc_download`):** `{"cmd":"nfc_download", "params":{"idx":0}}`
*   **Export Tags (`nfc_export`):** `{"cmd":"nfc_export"}`

### 6. 🌌 LoRa MeshCore Commands
*   **Start LoRa (`lora_start`):** `{"cmd":"lora_start", "params":{"mode":0, "freq":869.618, "ric":1234567}}` (mode: `0:MeshCore`, `1:Meshtastic`, `2:POCSAG`, `3:Bruce`. Optional freq in MHz and RIC pager address)
*   **Stop LoRa (`lora_stop`):** `{"cmd":"lora_stop"}`
*   **Send Message (`lora_send`):** `{"cmd":"lora_send", "params":{"text":"hello"}}`
*   **Send Advertisement (`lora_advert`):** `{"cmd":"lora_advert"}`
*   **Get History (`lora_history`):** `{"cmd":"lora_history"}`
*   **Set RIC Code (`lora_set_ric`):** `{"cmd":"lora_set_ric", "params":{"ric":1234567}}`
*   **Set Frequency (`lora_set_freq`):** `{"cmd":"lora_set_freq", "params":{"freq":869.525}}` (freq in MHz)
*   **Set Node Name (`lora_set_name`):** `{"cmd":"lora_set_name", "params":{"name":"SCRW"}}`
*   **Set POCSAG Function Bits (`lora_set_pocsag_func`):** `{"cmd":"lora_set_pocsag_func", "params":{"func":3}}` (func: 0-3)
*   **Set POCSAG Inversion (`lora_set_pocsag_inv`):** `{"cmd":"lora_set_pocsag_inv", "params":{"invert":true}}`

### 7. 🛜 WiFi & BLE Recon Commands
*   **WiFi Scan (`recon_wifi`):** `{"cmd":"recon_wifi"}`
*   **BLE Scan (`recon_ble`):** `{"cmd":"recon_ble", "params":{"duration":15}}`
*   **Get Results (`recon_results`):** `{"cmd":"recon_results"}`
*   **Stop Scan (`recon_stop`):** `{"cmd":"recon_stop"}`
*   **Targeted Deauth (`recon_deauth`):** `{"cmd":"recon_deauth", "params":{"bssid":"AA:BB:CC:DD:EE:FF","ch":6}}`
*   **Blackout / General Deauth (`deauth_all`):** `{"cmd":"deauth_all"}`
*   **Packet Sniffer (`sniffer_start`):** `{"cmd":"sniffer_start", "params":{"ch":11}}`
*   **Stop Sniffer (`sniffer_stop`):** `{"cmd":"sniffer_stop"}`
*   **Deauth Detect (`deauth_detect`):** `{"cmd":"deauth_detect"}`
*   **Evil Twin AP (`evil_twin`):** `{"cmd":"evil_twin", "params":{"ssid":"MyFreeWiFi","ch":1}}`
*   **Stop Evil Twin (`evil_twin_stop`):** `{"cmd":"evil_twin_stop"}`
*   **IP Tracer & Scanner (`recon_ip_trc`):** `{"cmd":"recon_ip_trc", "params":{"target":"google.com"}}`
*   **ARP Scan Start (`recon_arp_start`):** `{"cmd":"recon_arp_start"}`
*   **ARP Scan Results (`recon_arp_results`):** `{"cmd":"recon_arp_results"}`
*   **Target IP Traffic Sniff (`recon_ip_sniff`):** `{"cmd":"recon_ip_sniff", "params":{"ip":"192.168.1.50"}}`
*   **IP Sniff Results (`recon_ip_sniff_results`):** `{"cmd":"recon_ip_sniff_results"}`
*   **Custom Beacon Spam (`recon_beacon_spam`):** `{"cmd":"recon_beacon_spam", "params":{"ssids":["SSID1","SSID2"]}}`
*   **Start ADS-B Flight Tracking (`recon_adsb_start`):** `{"cmd":"recon_adsb_start", "params":{"lat":41.015, "lon":28.979, "name":"Istanbul"}}` (lat/lon coordinates and label)
*   **Get ADS-B Status & Flights (`recon_adsb_status`):** `{"cmd":"recon_adsb_status"}`
*   **WDGWars Cloud Sync (`wars_sync`):** `{"cmd":"wars_sync", "params":{"key":"API_KEY"}}`

### 8. 📁 Remote SD Card File Management Commands
*   **List SD Directory (`sd_list`):** `{"cmd":"sd_list", "params":{"path":"/"}}`
*   **Create SD Directory (`sd_mkdir`):** `{"cmd":"sd_mkdir", "params":{"path":"/newdir"}}`
*   **Delete File/Directory (`sd_delete`):** `{"cmd":"sd_delete", "params":{"path":"/file.txt"}}`
*   **Rename/Move File (`sd_rename`):** `{"cmd":"sd_rename", "params":{"old_path":"/old.txt", "new_path":"/new.txt"}}`
*   **Copy File (`sd_copy`):** `{"cmd":"sd_copy", "params":{"src":"/a.txt", "dest":"/b.txt"}}`
*   **Read File Content (`sd_read`):** `{"cmd":"sd_read", "params":{"path":"/file.txt"}}`
*   **Write File Content (`sd_write`):** `{"cmd":"sd_write", "params":{"path":"/file.txt", "content":"hello"}}`

---

## 🔵 Bluetooth Terminal Connection Guide (English)

The **SCR Terminal** exposes a Bluetooth Low Energy (BLE) Serial Interface using the **Nordic UART Service (NUS)** protocol. You can use any BLE Terminal App (e.g., *Serial Bluetooth Terminal* on Android, *Bluefy* on iOS, or `bluetoothctl` on Linux) to send JSON commands and receive asynchronous system events.

#### How to Connect:
1. Open the **WiFi** application on the watch.
2. Tap the **WATCH DOGS CONNECT** button to enable BLE.
3. The watch status bar will display `BLE ON` and print a unique 6-digit **BLE PIN** on the serial console or a fullscreen pairing overlay.
4. Open your BLE Terminal app on your phone/PC and scan for devices.
5. Connect to the device named **`PipBoy-xxxxx`** (where `xxxxx` is a unique suffix from the MAC address).
6. Enter the 6-digit PIN displayed on the watch screen when prompted by your system.
7. Once paired, the watch displays the **WATCH_DOGS** skull screen and dims brightness.
8. Set your BLE terminal app to use **`\n` (newline / LF)** as the end-of-line character (all JSON commands must end with `\n`).
9. Send any command from the API list above (e.g., `{"cmd":"status"}\n`).

---

# 📟 SCR Terminal (eski adıyla WDGWatch) — LilyGO T-Watch Ultra & T-Embed CC1101 / Plus Özel Yazılımı

```text
===================================================
||   ___   ___  ___    _____  ___  ___  __  __   ||
||  / __| / __|| _ \  |_   _|| __|| _ \|  \/  |  ||
||  \__ \| (__ |   /    | |  | _| |   /| |\/| |  ||
||  |___/ \___||_|_\    |_|  |___||_|\\|_|  |_|  ||
===================================================
```

![Tema](https://img.shields.io/badge/Tema-Retro%20Camg%C3%B6be%C4%9Fi-00E5FF?style=for-the-badge&logoColor=black)
![Cihaz](https://img.shields.io/badge/Donan%C4%B1m-T--Watch%20Ultra%20%7C%20T--Embed%20CC1101%20%26%20Plus-blue?style=for-the-badge)
![Amaç](https://img.shields.io/badge/Ama%C3%A7-G%C3%BCvenlik%20ve%20Ara%C5%9Ft%C4%B1rma-red?style=for-the-badge)
![Lisans](https://img.shields.io/badge/Lisans-GPL--3.0-green?style=for-the-badge)
[![Total Visitors](https://hits.sh/gitlab.com/sacriphanius/scr-terminal.svg?label=Total%20Visitors&color=00e5ff&labelColor=00151c)](https://hits.sh/gitlab.com/sacriphanius/scr-terminal/)

<div align="center">

<a href="https://ko-fi.com/siberbaba" target="_blank">
  <img src="kofi.jpg" alt="Support on Ko-fi" width="650" style="max-width:100%; border-radius: 8px;" />
</a>

<br/><br/>

| 📟 DEDSEC // WEB FLASHER |
| :---: |
| **WDGWatch firmware'ini doğrudan tarayıcınızdan yükleyin veya güncelleyin** |
| [![CONNECT & FLASH](https://img.shields.io/badge/BA%C4%9ELAN%20%26%20Y%C3%9CKLE-005f6b?style=for-the-badge&logo=esphome&logoColor=00e5ff&labelColor=00151c)](https://sacriphanius.gitlab.io/scr-terminal/) |

</div>

**LilyGO T-Watch S3 Ultra** (ESP32-S3, 410×502 AMOLED) ve **LilyGO T-Embed CC1101 & T-Embed CC1101 Plus** (ESP32-S3, 320×170 IPS, Döner Çark/Encoder) için geliştirilmiş, **SCR Terminal** olarak yeniden markalanan gelişmiş özel yazılımdır. Cihazınızı retro-siberbiyotik bir Pip-Boy terminaline dönüştürerek güvenlik araştırması, sanal pet yetiştiriciliği ve **Watch Dogs Go** mesh ekosistemi için tam donanımlı bir araç sunar.

---

## 🚀 Detaylı Önemli Özellikler (Türkçe)

### 🆕 LilyGO T-Embed CC1101 & Plus Desteği (Pip-Boy Sürümü)
*   **320×170 IPS Pip-Boy Arayüzü & Döner Çark Kontrolü:** Yüksek kontrastlı kalın IPS yazı tipi, döner çark (encoder) odaklı menü ve ekran klavyesi, `BACK` tuşuna 5 saniye basılı tutunca güvenli kapanma.
*   **CC1101 Sub-GHz & ProtoPirate Paketi:** 10 kanallı Frekans Analizörü, `READ RAW` (`OOK` / `2-FSK`), kayıtlı `.sub` oynatma, RF Jammer ve araç anahtarı kod çözücü/emülatör (**ProtoPirate**: `Kia V0–V7`, `Ford`, `Fiat`, `Honda`, `Renault`, `PSA`, `VAG`, `Subaru`, `Chrysler`, `Mazda`, `KeeLoq`, `FAAC`, `Nice`, `CAME`, `Somfy`, `SecPlus`).
*   **IR Evrensel Kumanda & IR Jammer:** Firmware içine sıkıştırılmış **~2.858 sinyallik** Flipper `.ir` veritabanı (`TV`, `Audio`, `Proj`, `LED`, `Fan`, `AC` — SD öncelikli), IR öğrenme/kaydetme ve 3 modlu IR Jammer (`38K FLOOD`, `SWEEP 36-40K`, `NEC STORM`).
*   **PN532 NFC + BLE & PN532 Skimmer Dedektörü:** ISO-14443A okuma, NDEF, Mifare Classic sözlük saldırısı, EMV okuyucu, NTAG yazıcı, kart emülasyonu ve `NimBLE` (`HC-03/05/06/BT-05/UART`) + `PN532` kombo Skimmer Dedektörü (RGB & buzzer alarmlı).
*   **WiFi + BLE Wardriving (WDGWars):** WiFi menüsü üzerinden durdurulana kadar ardışık Wi-Fi ve BLE taraması yaparak `/wdgwars/wardriving.csv` ve `/wdgwars/ble_wardriving.csv` dosyalarına doğrudan WDGWars senkronizasyonu için kayıt tutar.
*   **Güç Yönetimi & Light Sleep:** `BQ27220` + `BQ25896` gerçek LiPo voltaj eğrisi, ayarlardan seçilebilen `SCREEN OFF` süresi (`10s / 15s / 30s / 60s / NEVER`), ST7789 `SLPIN/SLPOUT` ve pil modunda ESP32-S3 Light Sleep.

### 🆕 Saat Kalibrasyonu, LoRa Frekans Seçici & Birleşik Recon Radarı
*   **Ayarlar — Saat Kalibrasyonu ve Manuel Saat Penceresi:** `-1 HOUR` / `+1 HOUR` butonlarının yanına `Manual C` eklendi; yukarı/aşağı oklar ve `OK` butonu içeren büyütülmüş `MANUAL TIME` penceresi ile çevrimdışı saat/dilim değişiklikleri `setenv("TZ")` ve `PCF8563` donanım RTC senkronizasyonu (`hwClockWrite`) sayesinde kalıcı hale getirildi.
*   **LoRa — MeshCore & Meshtastic Frekans Seçici:** Menüye girildiğinde otomatik başlatma kaldırıldı; **MeshCore** veya **Meshtastic** seçildiğinde bölge etiketli (`869.525 MHz (EU)`, `910.525 MHz (US)`, `906.875 MHz (US)`, AU/AS/EU433) büyük frekans seçim penceresi açılır.
*   **Recon — Birleşik Wi-Fi & BLE Sinyal Radarı:** Recon terminal seçim listesi artık hem **BLE cihazlarını** hem de **Wi-Fi ağlarını** (`[WIFI CHx]`) listeler; seçilen Wi-Fi ağı için de canlı RSSI, sinyal çubuğu ve tahmini mesafe takibi sunar.

### 1. 🔒 Retro Boot Ekranı & Hareket Kilidi
Cihaz başlatıldığında aşağıdaki adımları simüle eden bir **Retro Terminal Açılış Ekranı** devreye girer:
*   RAM ve ROM bütünlük testleri.
*   Donanım bileşenleri taraması (NFC, LoRa, IMU, GPS).
*   SD kart bağlantı kontrolü.
*   **Güvenlik Kilidi:** Animasyon oynatılırken ekran kaydırma (gesture) hareketleri tamamen kilitlenir; böylece sistem güvenli şekilde yüklenene kadar menülere geçilmesi engellenir.

### 2. 👾 SCR-Bit Sanal Pet (Terminal Droid)
Bileğinizde yaşayan retro piksel tarza sahip bir sanal robot:
*   **Evrim Sistemi:** Hayata Level 1 (altın pinli yeşil bir **Microchip**) olarak başlar. 100% XP'ye ulaştığında Level 2 (paletli, yanıp sönen anten LED'li ve hareketli kolları olan bir **Droid**) ünitesine evrimleşir.
*   **%0 Arka Plan Pil Tüketimi:** Saat pilini hızlıca tüketecek arka plan döngüleri (loop/task) yerine **RTC Zaman Farkı Hesaplaması** kullanılır. Uygulama kapalıyken geçen zaman NVS hafızası üzerinden hesaplanır; böylece açlık, sağlık ve temizlik durumları arka planda sıfır güç tüketimi ile güncellenir.
*   **Etkileşimli Butonlar ve Web Arayüzü (Web Arayüzü):**
    *   `FEED`: Kod paketleri enjekte ederek enerjiyi yeniler. *(Web arayüzünden kontrol edilebilir)*
    *   `HEAL`: Kernel kalibrasyonu gerçekleştirerek sağlığı iyileştirir. *(Web arayüzünden kontrol edilebilir)*
    *   `CLEAN`: Temizlik %50'nin altına düştüğünde yerde biriken kablo dışkılarını (`~=`) temizler. *(Web arayüzünden kontrol edilebilir)*
    *   `STATUS`: Alt kısımdaki kaydırılabilir terminal ekranına detaylı sistem durum loglarını yazdırır. *(Web arayüzünden anlık izlenebilir)*

### 3. 📡 Taktiksel RF Jammer
SX1262 alıcı-vericisini kullanarak güvenlik araştırması araçları sunar:
*   **Süre Sınırı Güvenliği:** Bir çalışma süresi (`10sn`, `20sn`, `30sn`, `1dk`, `3dk`, `5dk`) seçilmeden Jammer başlatılamaz **(Web Arayüzü)**.
*   **Geri Sayım Ekranı:** Jammer aktifleştiğinde ekran kırmızı renkli uyarı moduna geçer ve canlı bir geri sayım sayacı gösterir. Süre bitince otomatik olarak durur.

### 4. 🛜 WiFi Keşif, BLE Algılama, Hedef Sıralama ve Zaman Dilimi Yönetimi
*   **WiFi Tarama & Deauth:** 2.4GHz kanallarını tarar, BSSID ve RSSI değerlerini listeler. Yetkili deauth veya genel sinyal karartma (blackout) testleri için hedef seçimini sağlar **(Web Arayüzü)**.
*   **BLE Tracker & Otomatik Hedef Sıralama Motoru:** Çevredeki Bluetooth Low Energy cihazlarını tarar; ham paket yapısı ve MAC soneki eşleşmeleriyle Meshtastic düğümlerini (`Mesh-XXXX`, `0x6117`), Flipper Zero cihazlarını, MeshCore, Apple AirTag, SmartTag ve Kameraları (GoPro, Insta360, DJI, Sony, Canon, Nikon, Fuji, Ray-Ban Meta, Tuya ajan kameraları) tespit eder. Tespit edilen hedef cihazları otomatik olarak tarama listesinin en üstüne RSSI değerine göre dizer. **(Web Arayüzü)**.
*   **GPS Wardriving Modu:** Tespit edilen Wi-Fi erişim noktalarını anlık GPS koordinatlarıyla eşleştirir ve coğrafi konum verilerini doğrudan SD karta kaydeder.
*   **Dinamik Zaman Dilimi Ayarı (Saat Dilimi):** WiFi menüsünde **CLOCK** butonu eklenmiştir. Cihaz WiFi ağına bağlandığında aktifleşen bu buton, 38 farklı dünya şehrini içeren dokunmatik ve kaydırılabilir bir liste sunar. NVS'ye kaydedilir ve otomatik NTP senkronizasyonunu tetikler.

### 5. 🌌 Çoklu Protokol LoRa & FSK Radyo Entegrasyonu
Cihaz, dahili SX1262 alıcı-vericisini kullanarak çeşitli merkeziyetsiz telsiz ağları ve çağrı cihazı (pager) protokolleri ile haberleşebilir:
*   **MeshCore Protokolü**  
    ![MeshCore](https://img.shields.io/badge/MeshCore-00E5FF?style=for-the-badge&logo=hive&logoColor=black)  
    Watch Dogs Go mesh ağı için `869.618 MHz` (SF8 / BW62.5 / CR5) frekansında çalışır. HMAC-SHA256 paket doğrulama ve Ed25519 imzalı reklam paketleri desteği ile güvenli iletişim sunar.
*   **Meshtastic Protokolü**  
    ![Meshtastic](https://img.shields.io/badge/Meshtastic-005f6b?style=for-the-badge&logo=esphome&logoColor=00e5ff)  
    Merkeziyetsiz açık mesh mesajlaşması için standart `869.525 MHz` LongFast kanalı (SF11 / BW250 / CR5) üzerinde çalışır ve otonom NodeInfo duyuruları yayınlar.
*   **POCSAG Çağrı Cihazı (FSK Pager)**  
    ![POCSAG Pager](https://img.shields.io/badge/POCSAG_Pager-00E5FF?style=for-the-badge&logo=pagerduty&logoColor=black)  
    Alfanümerik çağrı cihazlarına ASCII formatında mesaj göndermek için ayarlanabilir RIC kodlu FSK modülasyonu (varsayılan `439.9875 MHz`). "Other Devices" ayar ekranından hedef çağrı kodunu (RIC) dinamik olarak değiştirebilirsiniz.
*   **Bruce Firmware Chat (FSK)**  
    ![Bruce Firmware](https://img.shields.io/badge/Bruce_Firmware-005f6b?style=for-the-badge&logo=gitbook&logoColor=00e5ff)  
    Bruce yazılımı kullanan cihazlarla FSK tabanlı LORA mesajlaşma uyumluluğu. En çok kullanılan frekanslar (`433.920 MHz`, `868.000 MHz`, `915.000 MHz`) arasında dinamik geçiş imkanı sağlar.
*   **LoRa Web ve Saat Terminal Arayüzü:** Gelen mesajları anlık olarak gösteren, 4 yöne kaydırılabilir retro konsol ekranı ve her protokol oturumu için SD kartta `/lora/` dizininde otomatik dosya tabanlı kayıt (log) tutma sistemi.

### 6. 🏷️ NFC Tarama, Emülasyon, Kırma (Dict Attack), EMV Okuyucu ve Boş Karta Yazma
*   **NFC Tarama:** ST25R3916 entegresini kullanarak 13.56 MHz NFC etiketlerini ve NDEF mesaj içeriklerini okur **(Web Arayüzü)**.
*   **NFC Kaydetme & Flipper Dışa Aktarma:** Okunan etiket verilerini SD karta kaydeder, Flipper Zero formatıyla uyumlu `.nfc` dosyası olarak dışa aktarır ve API ile Base64 formatında bilgisayara indirilmesini sağlar **(Web Arayüzü)**.
*   **NFC Emülasyon:** Kayıtlı etiket verilerini ST25R3916 üzerinden taklit eder (emüle eder).
*   **NFC Fiziksel Karta Yazma (NTAG213 / 215 / 216 / Ultralight):** Oluşturulan veya kaydedilen NDEF verilerini (Kişi Kartı vCard, Web Bağlantısı, WiFi, SMS, Telefon vb.) `0xA2` yazma komutlarıyla boş fiziksel NFC etiketlerine ve kartlarına sayfa sayfa (blok blok) yazar.
*   **Mifare Classic Şifre Kırma (Dict Attack):** Varsayılan fabrika şifreleri ve SD karttan yüklenen özel anahtarlar ile Mifare Classic kartların sektör şifrelerini kırmayı ve veriyi dump etmeyi dener.
*   **EMV Temassız Kart Okuyucu:** Ham APDU zincirlerini kullanarak temassız kredi/banka kartlarını tarar; kart numarasını (maskeli), son kullanma tarihini, kart markasını (Visa, Mastercard, Troy vb.) ve kart sahibi ismini ekrana getirir.
*   **Canlı NFC Taşıyıcı Spektrum İzleyici & Skimmer Dedektörü:** 400ms LVGL zamanlayıcı ile sürekli RF alan taraması, canlı tarama sayacı, görsel alan şiddeti göstergesi ve aktif tehdit avı için dinamik BAŞLAT/DURDUR toggle mekanizması.
*   **Kararlı RFAL Katmanı:** Maksimum donanımsal kararlılık için optimize edilmiş RFAL durum makineleri ve 50ms LDO/osilatör güç kararlılık gecikmeleri ile kesintisiz tarama döngüleri.

### 7. ⌨️ HID Denetleyici (BadUSB, BadBLE, Air Mouse)
*   **BadUSB ve BadBLE:** Kablolu USB veya kablosuz BLE HID üzerinden klavye/fare emülasyonu.
*   **Web Tabanlı DuckyScript Editörü ve SD Yönetimi (Web Arayüzü):**
    *   microSD karttaki `/badusb` klasöründeki dosyaları listeleme ve yükleme **(Web Arayüzü)**.
    *   Web editöründe hazırlanan betikleri doğrudan microSD karta kaydetme **(Web Arayüzü)**.
    *   Editördeki betiği anında USB veya BLE HID üzerinden tetikleme **(Web Arayüzü)**.
*   **Çoklu Klavye Düzenleri (Web Arayüzü):** TR (Türkçe) dahil 13 klavye dil düzenini destekler. Web modal arayüzünden dinamik seçilebilir **(Web Arayüzü)**.
*   **Air Mouse:** Dahili IMU hareketleriyle fare imleci kontrolü. Ekran üzeri Sol/Sağ tık ve Scroll bar desteği.
*   **BADLoRa (Uzun Menzilli Mesh HID Tetikleyici):**
    *   **Kilometrelerce Uzaktan Taktiksel Tetikleme:** İnternet veya hücresel ağa ihtiyaç duymadan, merkeziyetsiz Meshtastic LoRa mesh ağı üzerinden **kilometrelerce uzaktaki saatinize** uzaktan BadUSB DuckyScript komutları gönderip çalıştırmanızı sağlar.
    *   **Bekleme Modu & Kesintisiz Arka Plan Alıcısı:** Pil tasarrufu için varsayılan olarak pasiftir; **RF** menüsünden **`TOGGLE BADLoRa TRIGGER`** butonuna basıldığında aktifleşir. Bir kez aktif edildikten sonra saat kadranlarında gezinseniz, saat uykuya geçse veya farklı uygulamalar çalıştırılsa bile 7/24 arka planda şifreli mesajları dinlemeye devam eder.
    *   **PIN Doğrulaması & Özel Mesaj (DM) İzolasyonu:** Yetkisiz kişilerin veya genel kanal yayınlarının komut tetiklemesini önlemek için 4 haneli PIN kodu doğrulaması (varsayılan: `7392`) ve yalnızca saatin Node ID'sine özel atılan Direkt Mesaj (DM) koruması içerir.
    *   **Dinamik Klavye Dili Tanımlama:** Hedef bilgisayarın klavye dilini (`TR`, `US`, `DE`, `FR`, `UK`, `ES` vb.) doğrudan gönderdiğiniz LoRa DM mesajının içerisinde anlık olarak belirleyebilirsiniz.
    *   **Uzaktan Komut Sözdizimi (Sözdizimi):**
        *   `!run 7392 [DİL] <script.txt>` — SD karttaki DuckyScript payload'ını çalıştırır (Örn: `!run 7392 TR Terminal.txt`).
        *   `!cmd 7392 [DİL] <duckyscript>` — Anlık tek satırlık DuckyScript çalıştırır (Örn: `!cmd 7392 DE STRING hello\nENTER`).
        *   `!type 7392 [DİL] <metin>` — Anlık metin yazdırır ve ENTER'a basar (Örn: `!type 7392 TR powershell`).
*   **USB/HID Yaşam Döngüsü Yönetimi:** HID aktifken seri port (`/dev/ttyACM0`) çakışmalarını önlemek için USB PHY modüllerini otomatik yönetir.

### 8. 🎤 Ses Kaydedici (SD Karta Kayıt)
*   **Ortam Sesi Yakalama:** **Recon** menüsüne entegre edilen bu özellik sayesinde, saatin dahili PDM mikrofonu kullanılarak ortamdaki sesler doğrudan yakalanır.
*   **Düzenli SD Klasör Yapısı:** SD kart üzerinde `/rec` klasörü yoksa otomatik olarak oluşturulur ve kaydedilen dosyalar ardışık olarak `recrd_1.wav`, `recrd_2.wav` vb. şeklinde isimlendirilir.
*   **I2S Yaşam Döngüsü Koruması:** I2S donanım çakışmalarını ve kilitlenmelerini önlemek adına, ses kaydı başlangıcında ve bitişinde sürücüler (`i2s_driver_uninstall`) temiz bir şekilde yönetilir.

### 9. ✈️ ADS-B Uçuş Radarı (Canlı Uçak Takibi)
[adsb.fi](https://api.adsb.fi) genel API'si ile beslenen gerçek zamanlı uçak gözetleme paneli:
*   **Canlı Uçuş Listesi:** WiFi bağlantısı varken Recon menüsündeki **ADSB** butonu, cihazın GPS koordinatlarından itibaren yapılandırılabilir bir yarıçap (varsayılan: 150 km) içindeki tüm aktif uçakları listeler.
*   **Detaylı Telemetri:** Her uçak için ICAO hex kodu, çağrı işareti (callsign), irtifa (ft), yer hızı (kt), yön (°), dikey hız (fpm) ve squawk kodu görüntülenir.
*   **Rota Sorgulama:** Listeden bir uçağa dokunulduğunda asenkron olarak rota sorgulanır ve kalkış/varış havalimanı IATA kodları saat ekranında gösterilir.
*   **Otomatik Yenileme:** Panel açıkken her 30 saniyede bir veri otomatik yenilenir.
*   **Çevrimdışı Hata Yönetimi:** GPS bağlantısı yoksa veya WiFi bağlı değilse panel çökmek yerine açık bir hata durumu gösterir.

### 10. 🦋 Bit-Gotchi Recon Ajanı (Pasif El Sıkışma Avcısı)
SCR-Bit sanal peti, **Politician** pasif yakalama motoru sayesinde otonom bir siber-keşif ajanına dönüşür:
*   **Pasif EAPOL/PMKID Yakalama:** **BIT-GOTCHI** modu aktifleştirildiğinde, herhangi bir deauth çerçevesi göndermeden otonom kanal atlama (channel hopping) ve WPA el sıkışması yakalama devreye girer. Yakalanan tüm el sıkışmaları SD karttaki `/bit` klasörüne `.pcap` dosyası olarak kaydedilir.
*   **SD Log Loot Modalı:** Terminelin altındaki **SD LOG LOOT** butonu, yakalanan tüm `.pcap` dosyalarını boyutlarıyla birlikte listeleyen bir dosya tarayıcı modalı açar.
*   **Kelebek Yakalama Animasyonu:** Yeni bir el sıkışma yakalandığında, pet 3 saniye boyunca kelebek ağı animasyonu (`Ƹ̵̡Ӝ̵̨̄Ʒ 🕸️`) gösterir, +15 Enerji ve +25 XP kazanır, haptik titreşim tetiklenir ve durum NVS'e otomatik kaydedilir.
*   **Dedektif Şapkası Görsel Katmanı:** BIT-GOTCHI modu aktifken pet, `🎩` dedektif şapkası takar; mod kapatıldığında şapka kaybolur.
*   **Başarım Rozeti Sistemi (NVS ile kalıcı):**
    *   `🐾 First Step` — İlk el sıkışma yakalandığında açılır.
    *   `🕵️ Silent Detective` — Toplam 5 yakalama sonrasında açılır.
    *   `🏹 PMKID Hunter` — Bir PMKID paketi yakalandığında açılır.
*   **Rozet Görüntüleme:** **STATUS** butonuna basıldığında pet'in seviyesi, XP'si, canı ve kazanılan tüm rozetler terminal konsoluna yazdırılır.

### 11. 📟 Duyarlı Web Arayüzü & CLI Terminali
<table>
  <tr>
    <td width="40%"><img src="cli.png" alt="SCR Terminal Web UI" width="100%"></td>
    <td width="60%" valign="top">
      Saat, herhangi bir tarayıcıdan SCR Terminali ile uzaktan etkileşim kurmanıza ve onu kontrol etmenize olanak tanıyan entegre bir Web Sunucusuna sahiptir.
      <br/><br/>
      <b>Nasıl Bağlanılır:</b>
      <ol>
        <li>Saat ekranındaki <b>WiFi / WEB</b> uygulamasını açın.</li>
        <li><b>WEB SERVER ON / OFF</b> butonuna basarak web sunucusunu açın.</li>
        <li>Bilgisayarınızı veya akıllı telefonunuzu şu WiFi Erişim Noktasına bağlayın:
          <ul>
            <li><b>SSID:</b> <code>SCR Terminal</code></li>
            <li><b>Şifre:</b> <code>pip12345</code></li>
          </ul>
        </li>
        <li>Tarayıcınızı açın ve şu adrese gidin: <b><code>http://192.168.4.1</code></b></li>
      </ol>
      <b>Web Arayüzü Geliştirmeleri:</b>
      <ul>
        <li><b>Tam Ekran Esnek Arayüz:</b> CSS Flexbox kullanılarak yenilenen düzen sayesinde Terminal, SD Dosya Tarayıcısı ve Nano Editör tarayıcı pencerenizin %100 yüksekliğini doldurur.</li>
        <li><b>Retro CLI Kutu İmleç:</b> Premium retro yeşil terminal havası veren, içi dolu yanıp sönen kutu şeklinde tasarlanmış özel imleç.</li>
        <li><b>Otomatik Tarama Çıktısı:</b> WiFi/BLE taramaları tamamlandığında, sonuçları doğrudan terminal ekranına otomatik ve biçimlendirilmiş olarak döker.</li>
        <li><b>Flipper Zero Tespiti:</b> BLE taramalarında çevredeki Flipper Zero cihazlarını otomatik olarak <code>[FLIPPER]</code> etiketiyle işaretler.</li>
      </ul>
    </td>
  </tr>
</table>

#### 💻 Web Arayüzü Terminal Komutları:
*   **Genel Araçlar:** `help`, `clear`, `exit`, `sysinfo`, `status`, `brightness <10-255>`, `haptic`, `reboot`, `watchface`
*   **Kısayollar (Alias'lar):** 
    *   `wifi scan` veya `scan wifi` veya `wifi` -> Arka planda WiFi taraması başlatır.
    *   `ble scan [süre]` veya `scan ble` veya `ble` -> BLE taraması başlatır (varsayılan 10 saniye).
    *   `results` veya `scan results` veya `wifi results` -> En son taranan ağları ve cihazları listeler.
*   **Recon Alt Komutları:**
    *   `recon wifi` / `recon ble [süre]` / `recon stop` / `recon results`
    *   `deauth <bssid> <ch>` -> Hedef BSSID ve kanala yönelik deauth saldırısı başlatır.
    *   `blackout` -> Tespit edilen tüm AP'lere deauth saldırısı düzenler.
    *   `sniffer <ch>` / `sniffer stop` -> Belirtilen kanalda ham paket yakalar.
    *   `deauth detect` -> Gelen yönetim çerçevesi saldırılarını izler.
    *   `eviltwin <ssid> [ch]` / `eviltwin stop` -> Evil Twin sahte portalı başlatır.
    *   `arp scan` / `arp results` -> Yerel alt ağdaki aktif cihazları listeler.
    *   `ipsniff <ip>` / `ipsniff results` -> Ağ trafiğini analiz eder.
    *   `beaconspam <ssids>` / `beaconspam stop` -> Sahte SSID yayını başlatır.
    *   `adsb start <lat> <lon>` / `adsb status` -> Bölgedeki uçakları canlı takip eder.
    *   `ip_trc <hedef>` / `recon ip_trc <hedef>` -> DNS çözümleme, Geo-IP sorgulama ve port taraması gerçekleştirir. Raporlar SD kartta `/iptracer/tracing_X.csv` olarak kaydedilir.
    *   `wardriving start` / `wardriving stop` / `gps status` -> GPS wardriving erişim noktası kaydını açar veya kapatır.
*   **HID & AirMouse:**
    *   `airmouse start` / `airmouse stop` / `airmouse cal` -> Dahili IMU sensörü ile fare imlecini kontrol eder.
    *   `media <vol_up|vol_down|screenshot>` -> HID multimedya tuş sinyalleri gönderir.
*   **LoRa ve Telsiz:**
    *   `lora start [0:Mesh, 1:Meshtastic, 2:POCSAG, 3:Bruce]` / `lora stop` / `lora send <mesaj>`
    *   `lora history` -> Son alınan 20 telsiz/sohbet mesajını gösterir.
    *   `lora setname <isim>` / `lora setfreq <mhz>` / `lora setric <ric>`
*   **NFC İşlemleri:**
    *   `nfc scan` / `nfc stop` / `nfc save` / `nfc list` / `nfc emulate` / `nfc delete <idx>`
*   **RF Sub-GHz:**
    *   `rf jam <frekans_hz> [süre]` / `rf stop` / `rf status`
*   **SD Dosya Sistemi:**
    *   `ls` / `cd <klasör>` / `mkdir <ad>` / `rm <yol>` / `mv <kaynak> <hedef>` / `cp <kaynak> <hedef>`
    *   `cat <dosya>` / `write <dosya> <metin>` / `nano <dosya>` / `upload` / `download`

### 12. 🎨 Dinamik Pip-Boy Tema Motoru
*   **Evrensel Stiller:** Sistemdeki tüm UI öğelerini (kenarlıklar, butonlar, durum göstergeleri, klavyeler) dinamik olarak güncelleyen merkezi bir tema motoru.
*   **Eşzamanlı Renk Değişimi:** Tema değiştirildiğinde (örn. Camgöbeğinden Yeşile veya Kehribar rengine), arayüz anında yeniden çizilir ve cihazın yeniden başlatılmasına gerek kalmadan yeni görünüm uygulanır.
*   **Kalıcı Kişiselleştirme:** Kullanıcının tema tercihleri NVS hafızasına kaydedilir ve açılışta otomatik olarak yüklenir.
*   **Saat Kadranı Görsel Yenilikleri:** Tüm kadran düzenlerinde (Pip-Boy, Minimal, Analog) gerçek zamanlı CPU/İç sıcaklık gösterimi (°C) ve yuvarlatılmış çerçevelere sahip, aktif/pasif alarm durumuna göre renk değiştiren yeni görsel alarm ikonu.

### 13. 💡 Günlük Araçlar (El Feneri, Kronometre, Zamanlayıcı)
*   **El Feneri:** Çok durumlu acil durum flaşörü (Maksimum parlaklıkta sabit beyaz ışık, S.O.S Mors kodu flaşör modu ve Kapalı).
*   **Ultrasonik Hayvan Kovucu:** Saatin hoparlörünü kullanarak I2S üzerinden doğrudan yüksek frekanslı sweep (19.000 Hz ila 21.800 Hz) dalgaları yayınlar. Kedi, köpek ve haşereler için yakın mesafede caydırıcı etki oluştururken, çoğu insan tarafından duyulamaz.
*   **Zamanlama Araçları:** Yüksek hassasiyetli Kronometre ve titreşim bildirimli (haptik), ön tanımlı sürelere sahip Geri Sayım Sayacı içerir.
*   **LED Tabela Kontrolcüsü:** Harici LED tabelalara WiFi üzerinden metin göndermek için ergonomik, tam ekran ve Pip-Boy temasıyla uyumlu özel bir klavye modülü barındırır.

### 14. 🕵️‍♂️ BLE Whisper Pair Denetleyicisi
*   **Zafiyet Testi:** Çevredeki Bluetooth cihazlarını eşleştirme zafiyetlerine karşı test etmek için tasarlanmış özel bir BLE denetim aracı (0xFE2C FP servisindeki KBP karakteristiği).
*   **Aktif Etkileşim:** Seçilen hedeflere otomatik olarak bağlanır, karakteristik keşfi yapar ve yetkisiz bildirim (notification) sızıntılarını dinleyerek cihazları `[VULNERABLE]` (Savunmasız) veya `[SAFE]` (Güvenli) olarak işaretler.
*   **Denetim Günlüğü:** Tüm etkileşim denemelerini ve sonuçlarını daha sonra analiz edilmek üzere SD karttaki `/whisper/audit_log.json` dosyasına kaydeder.

### 15. 📡 Wi-Fi CSI İnsan Radarı (13 Kanallı Hareket Algılama & Aktif Probe Ping)
*   **Gerçek Zamanlı Sinyal Analizi:** 64 alt taşıyıcı (subcarrier) üzerindeki Wi-Fi Kanal Durum Bilgilerini (CSI) koklayarak genlik değişimlerini analiz eder ve çevredeki insan hareketlerini tespit eder.
*   **13 Kanallı Pasif Tarama & Durum Kurtarma:** Otomatik promiscuous mod resetleme ve kanal durum kurtarma ile 2.4GHz bandındaki 13 kanalın tamamını pasif modda otomatik tarar.
*   **Aktif 33Hz Probe Frame Enjeksiyonu:** Çevredeki AP'lerden zorunlu ACK yanıtı almak için saniyede ~33 kez 802.11 Probe Request paketi yayar. Bu sayede kablosuz ağda hiçbir harici veri akışı olmasa bile pil gücünde sürekli ve yüksek hızlı paket yakalama sağlanır.
*   **Pil Gücü ve Hassasiyet Optimizasyonu:** Maksimum RF çıkış gücü (19.5 dBm) ve optimize edilmiş alt taşıyıcı gürültü eşiği (0.4f) sayesinde pilde çalışırken de maksimum tespit menzili ve kararlılık sunar.
*   **Ortalanmış Radar Arayüzü:** AMOLED ekranın dairesel yerleşimine mükemmel uyum sağlayan, dinamik olarak genişleyen ve daralan çok halkalı bir sonar dalga radarı görüntüler.
*   **Kolay Erişim:** Sensör Uygulaması (Sensor App) menüsüne eklenen özel "HUMAN RADAR" butonu ile arayüze doğrudan ve kararlı bir şekilde geçiş imkanı.

### 16. 🧭 Premium Kronograf Saat Kadranı (Chronograph Watchface)
Premium retro-siberbiyotik estetikle tasarlanmış, Apple Watch'tan ilham alan analog kronograf kadranı:
*   **Çerçeveli Akrep ve Yelkovan:** Yüksek kontrast ve maksimum okunabilirlik için kenarları belirginleştirilmiş çift katmanlı kollar.
*   **Çift Alt-Kadran:** Üstte kronometre dakika göstergesi (0-30 dk) ve altta gerçek zamanlı saniye göstergesi (0-60 sn).
*   **Çift Çerçeveli Komplikasyon:** Saat 3 yönünde yüksek kontrastlı gün kutusu ve saat 9 yönünde gerçek zamanlı sıcaklık (°C) kutusu.
*   **Dinamik Tarih Başlığı:** Haftanın günü, ay ve yılı tamamen yazı olarak gösteren üst tarih göstergesi (örn: `THU, JULY 2026`).
*   **Dinamik Durum ve Pil Slotları:** Sol altta şarj animasyonlu pil yüzdesi ve sağ altta aktif arka plan servislerini (WiFi, BLE, GPS, LoRa, Bitgotchi, Ses Kaydı) gösteren dinamik durum slotu.
*   **Yazılı Alarm Butonu:** Sağ üst köşede gereksiz simgelerden arındırılmış şık ve sadece metin içeren alarm kontrol butonu.

### 17. 📡 Deauth Radarı ve Aktif Deauth Kalkanı (Shield)
Recon uygulamasında tam ekran adli Wi-Fi deauthentication analiz ve aktif savunma arayüzü:
*   **Sonarlı Radar Taraması:** Saldırganların tahmini mesafelerini ve sinyal güçlerini gösteren gerçek zamanlı sonar tarama animasyonu.
*   **13 Kanallı Spektrum Ekolayzırı:** 2.4GHz kanallarındaki trafik yoğunluğunu gösteren 13 kanallı görsel grafik bar ekolayzır.
*   **Adli Terminal Günlüğü:** Saldırganların MAC adreslerini, paket sayılarını, OUI satıcı bilgilerini ve tahmini yakınlık verilerini anlık olarak döken kaydırılabilir terminal penceresi.
*   **Aktif Deauth Kalkanı (SHIELD):** Gelen deauth ve disassociation yönetim saldırılarını anında tespit ederek, istemci cihazların ağdan düşmesini engellemek için yüksek öncelikli Re-Authentication ve Re-Association yanıt çerçeveleri enjekte eder.

### 18. ⚔️ ARP Man-in-the-Middle (MitM) & Toplu Bloklama (Group Block)
Recon uygulamasına entegre edilmiş gelişmiş ağ denetim aracı:
*   **Hedef ve Gateway Algılama:** ARP Tarama sonuçlarındaki herhangi bir cihaza dokunulduğunda MitM arayüzü açılır. Ağ geçidi IP'sini ve MAC adresini otomatik çözer.
*   **Çift Yönlü Zehirleme:** Hedef cihaz ile ağ geçidi arasına girerek ağ trafiğini cihaz üzerinden geçirir.
*   **Toplu Bloklama (Group Block) Arayüzü:** Ağdaki birden fazla cihazı aynı anda seçip toplu yalıtım ve erişim engelleme simülasyonu yapmayı sağlayan yüksek performanslı `lv_list` arayüzü.
*   **Gerçek Zamanlı Trafik Konsolu:** Ekran üzerinde canlı paket gönderim istatistiklerini gösterir ve ağdan geçen HTTP, DNS, TLS vb. protokol özetlerini listeler.

### 19. 🏃‍♂️ Striker Dijital Saat Kadranı
Spor tarzda tasarlanmış dijital saat kadranı düzeni:
*   **Hedef Adım Arkı:** Günlük adım hedefine yaklaşıldıkça dolan dairesel ilerleme halkası.
*   **Entegre Kısayollar:** Kadran üzerinden doğrudan Kronometre ve Alarm uygulamalarını açmayı sağlayan dokunmatik alanlar.
*   **Dinamik Alarm Durumu:** Alarm durumuna (açık/kapalı) göre renk değiştiren alarm butonu kenarlığı.

### 20. 🧘 Gevşeme Nefes Asistanı (Relaxation Breathing Assistant)
Stresi azaltmak ve odaklanmayı artırmak için kılavuzlu derin nefes egzersizleri sunar:
*   **Üç Klasik Mod:** **Box Breathing** (4sn nefes al, 4sn tut, 4sn ver, 4sn tut), **Sleep Breathing (4-7-8)** (4sn nefes al, 7sn tut, 8sn ver) ve **Equal Breathing** (5sn nefes al, 5sn ver) modlarını destekler.
*   **Dinamik Görsel Kılavuz:** Nefes alma sırasında genişleyen, tutma sırasında sabit kalan ve nefes verme sırasında küçülen, aktif temanın renkleriyle uyumlu, ekranın ortasında atan bir nefes dairesi görüntüler.
*   **Etkileşimli Arayüz:** Gerçek zamanlı geri sayım sayacı ve nefes modelleri arasında dinamik geçiş sağlayan dokunmatik **MODE** butonu.

### 21. ⚙️ Sistem Ayarları ve Tercih Yönetimi (System Settings)
Saat davranışı ve donanım kontrolü için özel bir yapılandırma yöneticisidir:
*   **Kalıcı Yapılandırma:** Yapılan değişiklikler NVS flaş belleğe ESP32 Preferences kütüphanesi ile kaydedilir (açılışta otomatik yüklenir).
*   **Sistem Kalibrasyonları:** AMOLED ekran parlaklığı (10-255) ve hoparlör ses seviyesi (0-100) için kaydırıcılar (sliders) ile haptik titreşim geri bildirimi açma/kapama anahtarı.
*   **Donanımsal RTC Senkronizasyonu:** Alarm kapatıldığında ve her 30 saniyede bir sistem saatini dahili donanımsal RTC çipi (PCF8563) ile otomatik senkronize ederek güç durumları arasında hassas zaman takibi sağlar.
*   **Zaman ve Tarih Kalibrasyonu:** Sistem saatini gerçek zamanlı senkronize etmek için manuel saat dilimi kaydırma (+1/-1 Saat) ayarı.
*   **Çoklu Renk Paleti Tema Değiştirici:** Cihazı yeniden başlatmaya gerek kalmadan 5 retro-siberbiyotik tema (Camgöbeği, Yeşil, Kehribar, Kırmızı, Mavi) arasında anında geçiş sağlar.
*   **Kaydet ve Çık Mekanizması:** Yanlışlıkla çıkışları önlemek için Ayarlar ekranında ekran kaydırma (gesture) hareketleri devre dışı bırakılmıştır. Kullanıcılar ayarları kaydetmek için "SAVE & QUIT" butonuna dokunmalıdır.
*   **Donanım Telemetri Paneli:** Boş RAM (Heap), PSRAM kullanımı, pil voltajı (V), pil yüzdesi (%) ve sistem çalışma süresini (uptime) canlı görüntüler.

### 22. 📷 QR Kod Üreteci
Pip-Boy estetiğine sahip, NFC derin bağlantı (deep-link) özellikli entegre QR kod üreteci:
*   **Anlık QR Oluşturma:** Dahili Pip-Boy temalı sanal klavye ile herhangi bir metin veya URL yazın; QR kodu doğrudan AMOLED ekran üzerinde gerçek zamanlı olarak oluşturulur ve gösterilir.
*   **SD Kart Kaydı & Özel Dosya Adı:** Oluşturulan QR içeriklerini SD karttaki `/qr/` klasörüne kaydederken özel dosya adı sorma modalı ile `.txt` formatında saklama imkanı.
*   **QR Geçmiş Tarayıcısı:** Daha önce kaydedilmiş tüm QR girişlerini SD karttan listeleyen özel bir geçmiş görünümü sayesinde, herhangi bir eski QR kodu tek dokunuşla yeniden oluşturabilirsiniz.
*   **NFC Derin Bağlantı (QR → NFC Emülasyon):** QR görünümündeki **NFC** butonuna basıldığında, mevcut QR içeriği `nfc_svc_add_ndef_tag` aracılığıyla canlı bir NDEF etiketi olarak anında enjekte edilir ve doğrudan NFC Emülasyon ekranına yönlendirilir; böylece herhangi bir QR içeriği ek yapılandırma gerektirmeksizin temassız olarak paylaşılabilir.
*   **Temaya Uyumlu Görünüm:** QR modül renkleri aktif Pip-Boy temasını dinamik olarak yansıtır (koyu/açık hücre renkleri genel renk paletine uyum sağlar).

### 23. 🌐 WatchDogs Go (WDGWars) Bulut Senkronizasyonu — Küresel Ekosistem Bağlantısı!
SCR Terminal'inizi **WatchDogs Go (WDGWars) Bulut Altyapısı** ile tam senkronize edin:
*   **Otonom Bulut Telemetrisi & Keşif Senkronizasyonu:** Saatinizle yakaladığınız tüm Wi-Fi ağlarını, wardriving GPS rotalarını, BLE takip verilerini, ADS-B uçak gözetleme kayıtlarını ve siber operatör başarımlarını doğrudan küresel WDGWars sunucularına (`api.watchdogsgo.com`) aktarın!
*   **Etkileşimli Ekran Modalı & Canlı İlerleme:** Özel senkronizasyon penceresi sayesinde "CSV Yükleniyor...", "Profil Eşitleniyor..." gibi canlı konsol bildirimleri, süreç çubuğu ve senkronizasyon tamamlandığında saatin ekranındaki istatistiklerin anında yenilenmesi!
*   **API & Komut Desteği:** Dokunmatik ekran modalı, Web CLI (`wars_sync`) veya BLE JSON komut seti (`wars_sync`) üzerinden tek tıkla bulut eşitlemesini başlatın!

---

## 📊 Özellik Tablosu (Türkçe)

| Özellik | T-Watch Ultra | T-Embed CC1101 & Plus | Web Arayüzü | BLE API | Not / Durum |
| :--- | :---: | :---: | :---: | :---: | :--- |
| 🕰️ **Saat Arayüzü & Sistem Bilgisi** | 🟢 Evet | 🟢 Evet | 🟢 Evet | `status` | Pip-Boy / Kronograf / Striker |
| 📳 **Haptik / Buzzer Geri Bildirimi** | 🟢 Evet (DRV2605) | 🟢 Evet (I2S Buzzer) | 🟢 Evet | `haptic` | Kararlı |
| ☀️ **Parlaklık & Ekran Kapanma Süresi** | 🟢 Evet (AMOLED) | 🟢 Evet (IPS + Light Sleep) | 🟢 Evet | `brightness` | `10s / 15s / 30s / 60s / NEVER` |
| 🧭 **Pusula (BHI260AP Vektör)** | 🟢 Evet | 🔴 Hayır | 🔴 Hayır | `compass` | T-Watch Ultra IMU |
| 📍 **GPS Konum ve Uydu Bilgisi** | 🟢 Evet | 🔴 Hayır | 🟢 Evet | `gps_on/off` | T-Watch Ultra GPS |
| 📶 **WiFi Recon (2.4GHz Tarama)** | 🟢 Evet | 🟢 Evet | 🟢 Evet | `recon_wifi` | Kararlı |
| 🛜 **BLE Tarama + Hedef Sıralama** | 🟢 Evet | 🟢 Evet | 🟢 Evet | `recon_ble` | Flipper/Mesh/AirTag/Kamera |
| 🚗 **WiFi + BLE Wardriving (WDGWars)** | 🟢 GPS | 🟢 WiFi+BLE | 🟢 Evet | `gps_wardriving_start` | SD'ye WDGWars CSV Kaydı |
| ⚡ **Hedefli WiFi Deauth / Blackout** | 🟢 Evet | 🟢 Evet | 🟢 Evet | `recon_deauth` | Çalışıyor |
| 🛡️ **Aktif Deauth Kalkanı (Shield)** | 🟢 Evet | 🟢 Evet | 🔴 Hayır | — | Aktif Savunma |
| 🕵️ **Paket Koklayıcı & Deauth Algılayıcı** | 🟢 Evet | 🟢 Evet | 🟢 Evet | `sniffer_start` | Pasif |
| 🛜 **SSID Beacon Spoofer** | 🟢 Evet | 🟢 Evet | 🔴 Hayır | — | 15 SSID'ye Kadar |
| 😈 **Evil Twin AP Oluşturucu** | 🟢 Evet | 🟢 Evet | 🟢 Evet | `evil_twin` | Sahte Portal |
| 🏷️ **NFC Tarama / Kayıt / Emülasyon / Yazma** | 🟢 ST25R3916 | 🟢 PN532 | 🟢 Evet | `nfc_scan` | NTAG21x / Mifare Dict / EMV |
| 🔍 **Skimmer Dedektörü** | 🟢 13.56MHz RF | 🟢 BLE + PN532 | 🔴 Hayır | — | HC-03/05/06/UART + NFC |
| 📡 **CC1101 Sub-GHz Analizör / RAW / `.sub`** | 🔴 Hayır | 🟢 Evet (CC1101) | 🔴 Hayır | — | 315 / 433 / 868 / 915 MHz |
| 🏴‍☠️ **ProtoPirate (Decode + Emulate)** | 🔴 Hayır | 🟢 Evet (CC1101) | 🔴 Hayır | — | 27+ Araç & Rolling Protokol |
| 📻 **RF Jammer + Geri Sayım** | 🟢 SX1262 | 🟢 CC1101 | 🟢 Evet | `rf_status` | Süre Kilitli |
| 📺 **IR Evrensel Kumanda + IR Jammer** | 🔴 Hayır | 🟢 Evet (~2.858 kod) | 🔴 Hayır | — | Gömülü Flipper DB + Öğrenme |
| 🌌 **LoRa MeshCore / Meshtastic / POCSAG / Bruce** | 🟢 SX1262 | 🔴 Hayır | 🟢 Evet | `lora_send` | Çoklu Bölge Frekans Seçici |
| 🌐 **WDGWars Bulut Senkronizasyonu** | 🟢 Evet | 🟢 Evet | 🟢 Evet | `wars_sync` | Canlı Bulut API |
| 👾 **SCR-Bit Sanal Pet + Bit-Gotchi** | 🟢 Evet | 🟢 Evet | 🟢 Evet | `pet_status` | PCAP → SD `/bit` |
| ⌨️ **BadUSB / BadBLE Klavye (HID)** | 🟢 Evet | 🟢 Evet | 🟢 Evet | `hid_status` | 13 Klavye Düzeni |
| 🖱️ **Air Mouse (IMU Jiroskop)** | 🟢 Evet | 🔴 Hayır | 🔴 Hayır | — | T-Watch Ultra IMU |
| ✈️ **ADS-B Uçuş Radarı (Canlı)** | 🟢 Evet | 🔴 Hayır | 🔴 Hayır | — | T-Watch Ultra |
| 🚨 **Hırsızlık Alarmı (Anti-Thief)** | 🟢 Evet | 🔴 Hayır | 🔴 Hayır | — | T-Watch Ultra IMU |
| 🎤 **Ses Kaydedici (SD Karta Kayıt)** | 🟢 Evet | 🟢 Evet | 🔴 Hayır | — | 16kHz 16-bit Mono |
| 🎨 **Dinamik Tema Motoru** | 🟢 Evet | 🟢 Evet | 🟢 Evet | `theme` | Camgöbeği/Yeşil/Kehribar/Kırmızı/Mavi |
| 💡 **El Feneri / Kovucu / Sayaçlar** | 🟢 Evet | 🟢 Evet (RGB Halka) | 🔴 Hayır | — | Haptik / Buzzer Alarmları |
| 🕵️‍♂️ **BLE Whisper Pair Denetleyicisi** | 🟢 Evet | 🟢 Evet | 🔴 Hayır | — | Zafiyet Testi |
| 📡 **Wi-Fi CSI İnsan Radarı** | 🟢 Evet | 🟢 Evet | 🔴 Hayır | — | 13-Kanal + 33Hz Probe |
| ⚔️ **ARP MitM & Toplu Bloklama** | 🟢 Evet | 🟢 Evet | 🔴 Hayır | — | Aktif Zehirleme |
| 🧘 **Gevşeme Nefes Asistanı** | 🟢 Evet | 🟢 Evet | 🔴 Hayır | — | Kararlı |
| ⚙️ **Sistem Ayarları ve Bilgisi** | 🟢 Evet | 🟢 Evet | 🟢 Evet | `brightness` / `haptic` | NVS + RTC Kayıtlı |
| 📷 **QR Kod Üreteci** | 🟢 Evet | 🟢 Evet | 🔴 Hayır | — | SD Kayıt + NFC Deep-Link |

---

## ⚙️ Donanım Özellikleri (Türkçe)

### LilyGO T-Watch S3 Ultra
*   **İşlemci:** ESP32-S3 (8MB PSRAM, 16MB Flash)
*   **Ekran:** 1.96 inç Dokunmatik AMOLED (410×502)
*   **NFC:** ST25R3916 HF Alıcı-Verici
*   **Sub-GHz RF:** SX1262 LoRa @ 868 / 915 MHz
*   **Sensörler:** BHI260AP Akıllı IMU + GPS Modülü
*   **Haptik & Güç:** DRV2605 LRA Motor, Li-Ion Batarya & AXP2101 PMU

### LilyGO T-Embed CC1101 & T-Embed CC1101 Plus
*   **İşlemci:** ESP32-S3 (8MB PSRAM, 16MB Flash)
*   **Ekran & Giriş:** 1.9 inç IPS TFT (320×170 ST7789) + Döner Çark (Encoder) + Geri Tuşu
*   **Sub-GHz RF:** CC1101 (315 / 433 / 868 / 915 MHz, dahili anten anahtarı)
*   **NFC:** PN532 13.56 MHz HF Alıcı-Verici
*   **Kızılötesi, Ses & RGB:** IR TX/RX, MAX98357A I2S Hoparlör, 8× WS2812B RGB Halka
*   **Güç:** Li-Po Batarya, BQ27220 Yakıt Göstergesi & BQ25896 Şarj Çipi

---

## 🛠️ Derleme ve Yükleme Kılavuzu (Türkçe)

Sisteminizde **PlatformIO**'nun (VSCode eklentisi veya CLI) yüklü olduğundan emin olun.

```bash
# Depoyu klonlayın
git clone https://github.com/sacriphanius/WDGWatch.git
cd WDGWatch

# Wi-Fi Ağ Ayarları (İsteğe Bağlı)
# src/wifi_config.example.h dosyasını src/wifi_config.h olarak kopyalayın ve Wi-Fi bilgilerinizi doldurun.

# LilyGO T-Watch Ultra için derleyin ve yükleyin
pio run -e twatch-ultra --target upload --upload-port /dev/ttyACM0

# LilyGO T-Embed CC1101 & Plus için derleyin ve yükleyin
pio run -e t-embed-cc1101 --target upload --upload-port /dev/ttyACM0

# Seri haberleşme ekranını başlatın
pio device monitor --baud 115200
```

---

## 🔌 Birleşik JSON Komut Kılavuzu (Türkçe)

Hem BLE Nordic UART hem de HTTP `POST /api/cmd` istekleri tek satırlık, `\n` (satır sonu / LF) ile sonlandırılmış JSON objelerini kabul eder. Aşağıda yazılım tarafından desteklenen komutların tamamı listelenmiştir.

### 1. ⚙️ Sistem Komutları
*   **Sistem Durumu (`status`):** `{"cmd":"status"}`
    *   *Yanıt:* `{"type":"status","time":"12:34:56","date":"2026-06-08","bat":92,"bat_v":4.15,"charging":false,"ntp":true,"heap":185,"lora":false,"nfc":false}`
*   **Versiyon Bilgisi (`version`):** `{"cmd":"version"}`
*   **Titreşim Testi (`haptic`):** `{"cmd":"haptic"}`
*   **Parlaklık Ayarı (`brightness`):** `{"cmd":"brightness", "params":{"v":150}}` (v: 10 ile 255 arası)
*   **Kadran Değiştirme (`watchface`):** `{"cmd":"watchface", "params":{"style":"next"}}` (style: `"next"` veya `"prev"`)
*   **Yeniden Başlatma (`reboot`):** `{"cmd":"reboot"}`
*   **Pusula Bilgisi (`compass`):** `{"cmd":"compass"}`
*   **GPS Aç (`gps_on`):** `{"cmd":"gps_on"}`
*   **GPS Kapat (`gps_off`):** `{"cmd":"gps_off"}`
*   **Wardriving Başlat (`gps_wardriving_start`):** `{"cmd":"gps_wardriving_start"}`
*   **Wardriving Durdur (`gps_wardriving_stop`):** `{"cmd":"gps_wardriving_stop"}`
*   **GPS Wardriving Durumu (`gps_status`):** `{"cmd":"gps_status"}`
*   **Sensör Telemetrisi (`sensor_data`):** `{"cmd":"sensor_data"}`

### 2. 👾 Sanal Pet Komutları
*   **Pet Durumu (`pet_status`):** `{"cmd":"pet_status"}`
    *   *Yanıt:* `{"type":"pet_status","level":2,"xp":45,"energy":80,"health":95,"cleanliness":70,"poops":1}`
*   **Besleme (`pet_feed`):** `{"cmd":"pet_feed"}`
*   **İyileştirme (`pet_heal`):** `{"cmd":"pet_heal"}`
*   **Temizleme (`pet_clean`):** `{"cmd":"pet_clean"}`

### 3. 📻 Sub-GHz RF Komutları
*   **Jammer Başlat (`rf_jammer_start`):** `{"cmd":"rf_jammer_start", "params":{"freq":433920000, "duration":10}}` (Hz cinsinden frekans, isteğe bağlı saniye cinsinden süre)
*   **Jammer Durdur (`rf_jammer_stop`):** `{"cmd":"rf_jammer_stop"}`
*   **RF Durumu (`rf_status`):** `{"cmd":"rf_status"}`
    *   *Yanıt:* `{"type":"rf_status","active":false,"freq":433920000}`

### 4. ⌨️ BLE & USB HID Klavye Komutları
*   **Klavyeyi Aktifleştir (`hid_start`):** `{"cmd":"hid_start"}`
*   **Klavyeyi Kapat (`hid_stop`):** `{"cmd":"hid_stop"}`
*   **Script Çalıştır (`hid_run_script`):** `{"cmd":"hid_run_script", "params":{"path":"pay.txt","ble":true,"layout":"US"}}`
*   **Anlık Script Çalıştır (`hid_run_instant`):** `{"cmd":"hid_run_instant", "params":{"script":"GUI r\nDELAY 500\nSTRING notepad.exe\nENTER","ble":true,"layout":"TR"}}`
*   **Klavye Düzenini Ayarla (`hid_set_layout`):** `{"cmd":"hid_set_layout", "params":{"layout":"TR"}}`
*   **Script Dosyalarını Listele (`hid_list_scripts`):** `{"cmd":"hid_list_scripts"}`
*   **Script İptali (`hid_abort_script`):** `{"cmd":"hid_abort_script"}`
*   **Script Kaydet (`hid_save_script`):** `{"cmd":"hid_save_script", "params":{"path":"pay.txt","content":"STRING hello"}}`
*   **Script Oku (`hid_read_script`):** `{"cmd":"hid_read_script", "params":{"path":"pay.txt"}}`
*   **HID Durumu (`hid_status`):** `{"cmd":"hid_status"}`
*   **AirMouse Başlat (`hid_airmouse_start`):** `{"cmd":"hid_airmouse_start"}`
*   **AirMouse Durdur (`hid_airmouse_stop`):** `{"cmd":"hid_airmouse_stop"}`
*   **AirMouse Kalibre Et (`hid_airmouse_calibrate`):** `{"cmd":"hid_airmouse_calibrate"}`
*   **Medya Tuş Kontrolü (`hid_media`):** `{"cmd":"hid_media", "params":{"action":"vol_up"}}` (action: `"vol_up"`, `"vol_down"`, `"screenshot"`)
*   **Fare Tıklaması (`hid_mouse_click`):** `{"cmd":"hid_mouse_click", "params":{"buttons":1}}`
*   **Fare Tekerlek Kaydırma (`hid_mouse_scroll`):** `{"cmd":"hid_mouse_scroll", "params":{"wheel":-1}}`

### 5. 🏷️ NFC Komutları
*   **Kart Okuma Başlat (`nfc_scan`):** `{"cmd":"nfc_scan"}`
*   **Kart Okumayı Durdur (`nfc_stop`):** `{"cmd":"nfc_stop"}`
*   **Kartı Kaydet (`nfc_save`):** `{"cmd":"nfc_save"}`
*   **Kartları Listele (`nfc_list`):** `{"cmd":"nfc_list"}`
*   **Sonraki Kartı Seç (`nfc_select_next`):** `{"cmd":"nfc_select_next"}`
*   **NFC Durumu (`nfc_status`):** `{"cmd":"nfc_status"}`
*   **Kart Sil (`nfc_delete`):** `{"cmd":"nfc_delete", "params":{"idx":0}}`
*   **Kart İndir (`nfc_download`):** `{"cmd":"nfc_download", "params":{"idx":0}}`
*   **Flipper Dışa Aktarma (`nfc_export`):** `{"cmd":"nfc_export"}`

### 6. 🌌 LoRa Komutları
*   **LoRa Başlat (`lora_start`):** `{"cmd":"lora_start", "params":{"mode":0, "freq":869.618, "ric":1234567}}` (mode: `0:MeshCore`, `1:Meshtastic`, `2:POCSAG`, `3:Bruce`. İsteğe bağlı frekans (MHz) ve RIC çağrı kodu)
*   **LoRa Durdur (`lora_stop`):** `{"cmd":"lora_stop"}`
*   **Mesaj Gönder (`lora_send`):** `{"cmd":"lora_send", "params":{"text":"hello"}}`
*   **Reklam Paketi Gönder (`lora_advert`):** `{"cmd":"lora_advert"}`
*   **Sohbet Geçmişi (`lora_history`):** `{"cmd":"lora_history"}`
*   **RIC Kodu Ayarla (`lora_set_ric`):** `{"cmd":"lora_set_ric", "params":{"ric":1234567}}`
*   **Frekans Ayarla (`lora_set_freq`):** `{"cmd":"lora_set_freq", "params":{"freq":869.525}}` (MHz cinsinden)
*   **Düğüm İsmi Ayarla (`lora_set_name`):** `{"cmd":"lora_set_name", "params":{"name":"SCRW"}}`
*   **POCSAG Fonksiyon Bitlerini Ayarla (`lora_set_pocsag_func`):** `{"cmd":"lora_set_pocsag_func", "params":{"func":3}}` (func: 0-3 arası)
*   **POCSAG Frekans Terslemeyi Ayarla (`lora_set_pocsag_inv`):** `{"cmd":"lora_set_pocsag_inv", "params":{"invert":true}}`

### 7. 🛜 WiFi & BLE Keşif Komutları
*   **WiFi Tarama (`recon_wifi`):** `{"cmd":"recon_wifi"}`
*   **BLE Tarama (`recon_ble`):** `{"cmd":"recon_ble", "params":{"duration":15}}`
*   **Tarama Sonuçları (`recon_results`):** `{"cmd":"recon_results"}`
*   **Taramayı Durdur (`recon_stop`):** `{"cmd":"recon_stop"}`
*   **Hedefli Deauth (`recon_deauth`):** `{"cmd":"recon_deauth", "params":{"bssid":"AA:BB:CC:DD:EE:FF","ch":6}}`
*   **Genel Deauth (`deauth_all`):** `{"cmd":"deauth_all"}`
*   **Paket Koklama (`sniffer_start`):** `{"cmd":"sniffer_start", "params":{"ch":11}}`
*   **Koklamayı Durdur (`sniffer_stop`):** `{"cmd":"sniffer_stop"}`
*   **Deauth Algılayıcı (`deauth_detect`):** `{"cmd":"deauth_detect"}`
*   **Sahte Erişim Noktası (`evil_twin`):** `{"cmd":"evil_twin", "params":{"ssid":"MyFreeWiFi","ch":1}}`
*   **Sahte Erişimi Kapat (`evil_twin_stop`):** `{"cmd":"evil_twin_stop"}`
*   **IP İzleyici & Tarayıcı (`recon_ip_trc`):** `{"cmd":"recon_ip_trc", "params":{"target":"google.com"}}`
*   **ARP Taraması Başlat (`recon_arp_start`):** `{"cmd":"recon_arp_start"}`
*   **ARP Sonuçlarını Çek (`recon_arp_results`):** `{"cmd":"recon_arp_results"}`
*   **Hedef IP Trafik Koklama (`recon_ip_sniff`):** `{"cmd":"recon_ip_sniff", "params":{"ip":"192.168.1.50"}}`
*   **IP Trafik Sonuçları (`recon_ip_sniff_results`):** `{"cmd":"recon_ip_sniff_results"}`
*   **Özel Beacon Spam Yayını (`recon_beacon_spam`):** `{"cmd":"recon_beacon_spam", "params":{"ssids":["SSID1","SSID2"]}}`
*   **ADS-B Uçuş Takibi Başlat (`recon_adsb_start`):** `{"cmd":"recon_adsb_start", "params":{"lat":41.015, "lon":28.979, "name":"Istanbul"}}` (enlem/boylam koordinatları ve konum ismi)
*   **ADS-B Durum ve Uçuş Listesini Al (`recon_adsb_status`):** `{"cmd":"recon_adsb_status"}`
*   **WDGWars Bulut Senkronizasyonu (`wars_sync`):** `{"cmd":"wars_sync", "params":{"key":"API_ANAHTARI"}}`

### 8. 📁 Uzaktan SD Kart Dosya Yönetimi Komutları
*   **SD Klasör İçeriğini Listele (`sd_list`):** `{"cmd":"sd_list", "params":{"path":"/"}}`
*   **SD Klasör Oluştur (`sd_mkdir`):** `{"cmd":"sd_mkdir", "params":{"path":"/yeni_klasor"}}`
*   **Dosya/Klasör Sil (`sd_delete`):** `{"cmd":"sd_delete", "params":{"path":"/dosya.txt"}}`
*   **Dosyayı Yeniden Adlandır / Taşı (`sd_rename`):** `{"cmd":"sd_rename", "params":{"old_path":"/eski.txt", "new_path":"/yeni.txt"}}`
*   **Dosya Kopyala (`sd_copy`):** `{"cmd":"sd_copy", "params":{"src":"/a.txt", "dest":"/b.txt"}}`
*   **Dosya İçeriğini Oku (`sd_read`):** `{"cmd":"sd_read", "params":{"path":"/dosya.txt"}}`
*   **Dosyaya Veri Yaz (`sd_write`):** `{"cmd":"sd_write", "params":{"path":"/dosya.txt", "content":"merhaba"}}`

---

## 🔵 Bluetooth Terminal Bağlantı Kılavuzu (Türkçe)

**SCR Terminal**, **Nordic UART Service (NUS)** protokolünü kullanarak Bluetooth Low Energy (BLE) üzerinden çalışan bir kablosuz seri terminal sunar. Herhangi bir BLE Terminal uygulaması (örneğin Android'de *Serial Bluetooth Terminal*, iOS'ta *Bluefy* veya Linux'ta `bluetoothctl`) kullanarak cihaza JSON komutları gönderebilir ve sistem durum loglarını canlı olarak alabilirsiniz.

#### Nasıl Bağlanılır:
1. Saatteki **WiFi** uygulamasını açın.
2. BLE modülünü aktif hale getirmek için **WATCH DOGS CONNECT** butonuna dokunun.
3. Saat ekranında `BLE ON` yazısı görünecektir. Cihaz ilk kez eşleşiyorsa ekranda 6 haneli **BLE PIN** kodu belirecektir.
4. Telefon veya bilgisayarınızdaki BLE Terminal uygulamasını açarak tarama yapın.
5. **`PipBoy-xxxxx`** (buradaki `xxxxx` MAC adresine özel benzersiz koddur) isimli cihaza bağlanın.
6. Bağlantı esnasında telefon/PC ekranında şifre istendiğinde, saat ekranındaki 6 haneli PIN kodunu girin.
7. Eşleşme tamamlandığında saat ekranı **WATCH_DOGS** kuru kafa görseline geçecek ve parlaklığı kısacaktır.
8. Terminal uygulamanızın satır sonu karakterini **`\n` (LF / satır sonu)** olarak ayarlayın (JSON komutları `\n` ile sonlanmak zorundadır).
9. Yukarıdaki API listesinde yer alan herhangi bir komutu gönderin (örneğin: `{"cmd":"status"}\n`).

---

> [!WARNING]
> ## ⚠️ EDUCATIONAL PURPOSES ONLY / SADECE EĞİTİM AMAÇLIDIR
> **English:** This firmware and its features (such as RF transmission, Wi-Fi deauthentication, packet sniffing, etc.) are developed strictly for educational, testing, and authorized security research purposes. The developers and contributors take no responsibility for any misuse, damage, or legal consequences resulting from illegal operations of this software. Always comply with local radio communication and cybersecurity laws.
> 
> **Türkçe:** Bu yazılım ve içerdiği özellikler (RF sinyal gönderimi, Wi-Fi deauth, paket koklama vb.) yalnızca eğitim, test ve yetkili güvenlik araştırmaları amacıyla geliştirilmiştir. Geliştiriciler ve katkıda bulunanlar, bu yazılımın yasal olmayan veya zararlı amaçlarla kullanılmasından ötürü hiçbir sorumluluk veya yasal yükümlülük kabul etmez. Her zaman yerel radyo frekansı ve siber güvenlik yasalarına uyunuz.

## 🤝 Credits & Special Thanks / Katkıda Bulunanlar & Teşekkürler

### English
* Special thanks to **[@bmorcelli](https://github.com/bmorcelli)** for the excellent Wi-Fi Deauthentication improvements and other invaluable code assistance that significantly enhanced the stability and performance of the Recon service.
* Special thanks to **[Amal Dileep](https://github.com/amaldileep-tech)** for their invaluable contribution to diagnosing and resolving the NFC scan reliability issue, which significantly improved the stability of the NFC subsystem.

### Türkçe
* Recon servisinin kararlılığını ve performansını önemli ölçüde artıran mükemmel Wi-Fi Deauthentication geliştirmeleri ve diğer değerli kod yardımlarından ötürü **[@bmorcelli](https://github.com/bmorcelli)**'ye teşekkür ederiz.
* NFC tarama kararlılığı sorununu tespit edip çözüme kavuşturmamızdaki değerli katkıları için **[Amal Dileep](https://github.com/amaldileep-tech)**'e içtenlikle teşekkür ederiz; bu katkı NFC alt sisteminin güvenilirliğini önemli ölçüde artırmıştır.

---

## 📄 License & Copyright / Lisans ve Telif Hakkı

### English
**Copyright (C) 2026 sacriphanius. All rights reserved.**

This program is free software: you can redistribute it and/or modify it under the terms of the **GNU General Public License v3 (GPLv3)** as published by the Free Software Foundation.

Under this license:
*   **Ownership Protection:** The original copyright remains with the author (`sacriphanius`). No one may claim sole ownership of this project or its derivatives.
*   **Copyleft Condition:** Any modified versions or derivative works of this software **must** also be open-source and licensed under the same GPLv3 license.
*   **Liability:** This software is provided "as is", without warranty of any kind.

For the full license terms, see the [LICENSE](file:///home/sacriphanius/Masaüstü/xiaozhieyes/WDGWatch/LICENSE) file.

---

### Türkçe
**Telif Hakkı (C) 2026 sacriphanius. Tüm Hakları Saklıdır.**

Bu program özgür bir yazılımdır: Free Software Foundation tarafından yayınlanan **GNU Genel Kamu Lisansı v3 (GPLv3)** koşulları altında yeniden dağıtabilir ve/veya değiştirebilirsiniz.

Bu lisans kapsamında:
*   **Mülkiyet Koruması:** Orijinal telif hakları yazara (`sacriphanius`) aittir. Hiç kimse bu projenin veya türevlerinin tek başına hak sahibi olduğunu iddia edemez.
*   **Paylaşım Koşulu (Copyleft):** Bu yazılımın değiştirilmiş veya türetilmiş herhangi bir sürümü de **açık kaynak kodlu** olmak ve aynı GPLv3 lisansı altında dağıtılmak zorundadır.
*   **Sorumluluk:** Bu yazılım, herhangi bir garanti verilmeksizin "olduğu gibi" sunulmaktadır.

Tüm lisans koşulları için [LICENSE](file:///home/sacriphanius/Masaüstü/xiaozhieyes/WDGWatch/LICENSE) dosyasına bakabilirsiniz.
