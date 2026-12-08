#pragma once

// 1 = ESP32 opens its own Wi-Fi (iPad joins it). 0 = join your router.
#define USE_ACCESS_POINT 1

#define AP_SSID     "esp32-osc-grid"
#define AP_PASSWORD "change-me-1234"   // at least 8 characters
#define AP_CHANNEL  6                  // Apple's AirDrop channel, fewer latency spikes

#define STA_SSID     "your-router"
#define STA_PASSWORD "your-password"

// Same ports as toga's README, so only the host changes in TouchOSC.
#define OSC_LISTEN_PORT 10111          // TouchOSC "Send Port"
#define OSC_REPLY_PORT  8002           // TouchOSC "Receive Port"

// Lower = less current drawn from Teletype's USB port, less range.
#define WIFI_TX_POWER WIFI_POWER_11dBm
