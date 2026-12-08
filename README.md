# ESP32 OSC-Grid

Use an iPad (or any other TouchOSC-compatible device) as a monome grid alternative for Teletype. A XIAO ESP32-S3 plugs into Teletype's USB port and acts as a 16x8 grid. TouchOSC runs the [toga](https://github.com/wangpy/toga) controller file and sends interactions to the ESP32 over Wi-Fi.

```
Tablet (TouchOSC + toga)  <-- Wi-Fi / OSC -->  ESP32-S3  <-- USB -->  Teletype
```

<p>
  <img src="images/setup.jpg" width="62%" alt="Teletype in a Eurorack case with an iPad showing a 16x8 grid of round buttons">
  <img src="images/demo.gif" width="30%" alt="Playing the iPad grid while Teletype responds">
</p>

## Good to know
**The firmware is 100% AI-written.** All I did was ask Claude whether I could use TouchOSC on my iPad with an ESP32 plugged into Teletype as a grid. We went with toga because it already existed. I've tested it and it works quite well. Now I gotta learn all the grid OPs :D

**It's powered by Teletype's USB port.** Monome's schematic puts a 0.6 A power switch on that port. The XIAO should stay well under that (see [Power](#power)). If you use a different board with extra LEDs or sensors, you need to watch out for that.

**Keyboard and grid can't share the port.** Teletype doesn't support USB hubs, so write your scene with the keyboard first (use the grid view via ALT-G or LIVE.G to test), then swap in the ESP32. Or use a USB switch like the [two>one](https://github.com/scanner-darkly/two-one).

**toga's arc knobs are ignored.** It's grid only. I removed them from my layout, see [Customizing toga](#customizing-toga).

## Contents
- [What you need](#what-you-need)
- [Flashing the ESP32](#flashing-the-esp32)
- [TouchOSC setup](#touchosc-setup)
- [Customizing toga](#customizing-toga)
- [Troubleshooting](#troubleshooting)
- [Power](#power)

## What you need
| Part | Notes |
|---|---|
| [Seeed XIAO ESP32-S3](https://wiki.seeedstudio.com/xiao_esp32s3_getting_started/) | Other ESP32-S3 boards should work too, as long as you use the S3's native USB port |
| Antenna | The one that comes with the XIAO. Use it, because the sketch turns transmit power down to 11 dBm. Without it, you might not see the Wi-Fi AP |
| [Case](https://makerworld.com/en/models/2145189-seeed-studio-antenna-case-esp32-c3-esp32-c6-s3) | Optional 3D-printed case for the XIAO, with room for the antenna |
| USB-C to USB-A cable | From the XIAO to Teletype |
| iPad / tablet / whatever | With [TouchOSC](https://hexler.net/touchosc) and [toga](https://github.com/wangpy/toga) installed |

## Flashing the ESP32
1. Open `esp32-osc-grid/esp32-osc-grid.ino` in the Arduino IDE (ESP32 core 3.x, I built it on 3.3.9).
2. Pick "XIAO_ESP32S3" as the board and set these in the Tools menu:
   - USB Mode: **USB-OTG (TinyUSB)**
   - USB CDC On Boot / MSC On Boot / DFU On Boot: **Disabled**

   <img src="images/arduino-tools.png" width="400" alt="Arduino IDE Tools menu with the settings above">

3. Change the Wi-Fi `AP_PASSWORD` in `config.h`.
4. Upload over USB-C. If the port doesn't show up, hold BOOT while you plug the XIAO in.
5. Plug the XIAO into Teletype.

By default the ESP32 opens its own Wi-Fi access point. To join your home network instead, set `USE_ACCESS_POINT 0` and fill in `STA_SSID` / `STA_PASSWORD`. Your router's device list shows the IP address it gets.

## TouchOSC setup
1. Join the Wi-Fi `esp32-osc-grid`.
2. In TouchOSC, set the OSC connection (connection 1, UDP) to: host `192.168.4.1`, send port `10111`, receive port `8002`.

   <img src="images/touchosc-settings.jpg" width="400" alt="TouchOSC OSC connection settings">

3. Allow local network access if your device asks.
4. Run toga and tap the green button. Tap it again any time to release stuck keys.

Once the grid is connected, Teletype's front button switches grid control mode on and off. That's a quick way to check that Teletype has detected the grid.

## Customizing toga
The toga layout is a normal TouchOSC file, so you can open it in the TouchOSC editor and customize it. I deleted the arc knobs and changed the buttons' shape and color.

The firmware only cares about the OSC addresses, so keep these:
- grid buttons `/togagrid/1` to `/togagrid/128`, numbered row by row from the top left
- the green connect button `/toga_connection`

<img src="images/grid-closeup.jpg" width="400" alt="Close-up of the round teal grid buttons, some lit">

## Troubleshooting
Open `http://192.168.4.1/` on your tablet to see a status page.

| Reading | Meaning |
|---|---|
| `usb_mounted 0` | Teletype hasn't picked up the device. Check the port, the cable and the Tools settings, then replug |
| `size_queries 0` | Detected, but Teletype didn't start grid setup. Replug |
| `led_frames 0` | No LED data yet. Load a scene with grid OPs |
| `osc_messages 0` | The tablet isn't reaching the ESP32. Check the Wi-Fi, host and port |
| `uptime_s` keeps restarting | Power problem |

## Power
From monome's Teletype schematic: +12 V → 5 V regulator → TPS2021 switch → USB port. The switch handles 0.6 A continuous.

The S3 draws up to 340 mA while transmitting at full power. In the worst case, that adds roughly 0.17 A to your case's +12 V rail. The sketch turns transmit power down to 11 dBm to reduce that load (`WIFI_TX_POWER` in `config.h`). I'll add some measurements from my setup later.

Older green Teletype boards are a different story. Monome says they can't supply enough power for a grid over USB, so proceed with caution.

> [!WARNING]
> If you add external power, never connect a second 5 V supply to Teletype's USB 5 V line (VBUS). Instead, separate the two VBUS lines and only connect GND and the two data lines.

## License
MIT, see [LICENSE](LICENSE).

# The End
I hope this was a fun project and you got through with ease. If you're having difficulties at any point, please reach out. You can join my [Discord Server](https://glnnk.art/discord) for support.
I'd also love to see your creations! Tag me on [Instagram](https://instagram.com/glnnk.art) or send me a photo to add here.
You can [Buy me a coffee](https://www.paypal.com/paypalme/finnglink) if you've found my work helpful :)