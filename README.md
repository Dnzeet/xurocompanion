# DS4 Companion Bridge (TTGO T-Display, 16 MB ESP32)

**FW BY DNZEEY** — Turns a classic LilyGo TTGO T-Display (ESP32, 16 MB Flash) into a low-latency wireless bridge between a **Sony DualShock 4** (Bluetooth Classic via Bluepad32) and **Android** (standard BLE HID Gamepad, no Android app required), with on-device **gyro-to-stick / steering** processing, button remapping, NVS profiles, and an offline **LittleFS Web UI**.

---

## Flashing

### Option 1: Merged Binary (Recommended)
Flash `merged-firmware.bin` from GitHub Actions artifacts at offset `0x0`:
```bash
esptool.py --chip esp32 --baud 921600 write_flash 0x0 merged-firmware.bin
```

### Option 2: PlatformIO CLI
```bash
pio run -e ttgo-t-display -t upload
pio run -e ttgo-t-display -t uploadfs
```

---

## Pairing

1. **Pair DualShock 4 to TTGO:**
   - On the **Status** page, click **Bottom (GPIO0)** or **Top (GPIO35)** to enable `PAIRING (PS+Share)`.
   - Hold **PS + Share** on the DS4 until the lightbar double-blinks white. It will connect and turn blue.
2. **Pair TTGO to Android:**
   - Open Android **Settings → Bluetooth → Pair new device**.
   - Select **DS4 Bridge** and confirm pairing.

---

## TTGO Controls

* **Hold Top (GPIO35, 0.35 s):** Next page (auto-repeats)
* **Hold Bottom (GPIO0, 0.35 s):** Previous page (auto-repeats)
* **Click Bottom (GPIO0):** Select / cycle / toggle on current page
* **Double-click Top (GPIO35, < 450 ms):** Power off (deep sleep; single press Top wakes)

---

## Web UI (Config Mode)

1. Navigate to the **CONFIG WEB** page on the TTGO and click **Bottom (GPIO0)** to start Wi-Fi.
2. Connect your phone/PC to the AP shown on screen (default `DS4-Bridge` / `12345678`) and open `http://192.168.4.1`.
3. Configure **Gyro**, **Button Remaps**, **Calibration**, **Live Monitor**, **Profiles**, and **Device** settings offline.

---

## HID Mapping Reference

| DS4 Input | Default HID Output |
| :--- | :--- |
| Left Stick | `X`, `Y` (16-bit signed) |
| Right Stick | `Z`, `Rz` (16-bit signed) |
| L2 / R2 Triggers | `Rx`, `Ry` (0–255) + Buttons 7 / 8 |
| D-Pad | Hat Switch (`0..7`, `8` neutral) |
| Cross / Circle / Square / Triangle | Buttons 1 / 2 / 3 / 4 |
| L1 / R1 / Share / Options / L3 / R3 / PS / Touchpad | Buttons 5 / 6 / 9 / 10 / 11 / 12 / 13 / 14 |
