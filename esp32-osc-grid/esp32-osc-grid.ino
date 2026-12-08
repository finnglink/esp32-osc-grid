// ESP32-S3 bridge: TouchOSC running toga  <--Wi-Fi/OSC-->  Monome Teletype (USB)
//
// Board: ESP32-S3. Arduino IDE settings:
//   USB Mode: "USB-OTG (TinyUSB)"   USB CDC On Boot: "Disabled"
//   USB DFU On Boot: "Disabled"     USB MSC On Boot: "Disabled"
// Teletype goes on the S3's native "USB" port, not the "UART" port.

#include <Arduino.h>
#include <WiFi.h>
#include <WiFiUdp.h>
#include <WebServer.h>
#include "USB.h"
#include "USBCDC.h"
#include "tusb.h"
#include "config.h"
#include "grid_protocol.h"

#ifndef CONFIG_IDF_TARGET_ESP32S3
#error "This sketch is written for the ESP32-S3."
#endif
#if ARDUINO_USB_MODE
#error "Set Tools > USB Mode to 'USB-OTG (TinyUSB)'."
#endif
// Teletype only accepts the device if the serial data interface is the LAST
// USB interface, so nothing may be added next to our one CDC port.
#if ARDUINO_USB_CDC_ON_BOOT || ARDUINO_USB_MSC_ON_BOOT || ARDUINO_USB_DFU_ON_BOOT
#error "Disable USB CDC / MSC / DFU On Boot in the Tools menu."
#endif

using namespace grid;

USBCDC teletype(0);
WiFiUDP udp;
WebServer web(80);

static uint8_t led[KEYS];     // brightness 0..15 as last sent by Teletype
static int8_t shown[KEYS];    // what the iPad was last told, -1 = resend
static bool held[KEYS];
static MextParser parser;
static TxQueue tx;
static IPAddress ipad;
static bool haveIpad = false;
static uint32_t keyEvents = 0, oscPackets = 0;
static volatile bool stationLeft = false;

// ---------- keys ----------
static void setKey(int i, bool down) {
  if (held[i] == down) return;
  if (!tx.push(down ? 0x21 : 0x20, i % COLS, i / COLS)) return;
  held[i] = down;
  keyEvents++;
  if (!down) shown[i] = -1;   // TouchOSC cleared the button on release
}

static void releaseAll() {
  for (int i = 0; i < KEYS; i++) setKey(i, false);
}

// ---------- USB ----------
// We bypass USBCDC::write() on purpose: it sends nothing until the host raises
// DTR, and Teletype never does.
static void pumpUsbTx() {
  if (!tud_mounted()) {          // unplugged: forget queued and held keys
    tx.clear();
    memset(held, 0, sizeof(held));
    return;
  }
  bool wrote = false;
  while (const uint8_t *m = tx.front()) {
    // Keep every packet below 64 bytes: Teletype discards full 64-byte reads.
    const uint32_t queued = CFG_TUD_CDC_TX_BUFSIZE - tud_cdc_n_write_available(0);
    if (queued + 3 > 63) break;
    tud_cdc_n_write(0, m, 3);
    tx.pop();
    wrote = true;
  }
  if (wrote || tud_cdc_n_write_available(0) < CFG_TUD_CDC_TX_BUFSIZE)
    tud_cdc_n_write_flush(0);
}

static void readUsb() {
  static uint32_t lastByte = 0;
  if (parser.midFrame() && millis() - lastByte > 100) parser.reset();
  while (teletype.available() > 0) {
    lastByte = millis();
    if (parser.feed(uint8_t(teletype.read()), led))
      tx.push(0x03, COLS, ROWS);
  }
}

// ---------- OSC ----------
static void resendAll() { memset(shown, -1, sizeof(shown)); }

static void sendOsc(const char *addr, float value) {
  uint8_t pkt[32];
  const size_t n = buildOscFloat(pkt, addr, value);
  udp.beginPacket(ipad, OSC_REPLY_PORT);
  udp.write(pkt, n);
  udp.endPacket();
}

static void readOsc() {
  static uint8_t pkt[512];
  for (int guard = 0; guard < 32; guard++) {
    const int size = udp.parsePacket();
    if (size <= 0) return;
    const IPAddress from = udp.remoteIP();
    const int n = udp.read(pkt, sizeof(pkt));
    if (n <= 0 || size > int(sizeof(pkt))) continue;
    parseOsc(pkt, n, [&](const OscEvent &e) {
      oscPackets++;
      if (!haveIpad || ipad != from) {
        releaseAll();
        ipad = from;
        haveIpad = true;
        resendAll();
      }
      if (e.kind == OscKind::Key) {
        setKey(e.index, e.down);
      } else {
        // toga's green button: (re)connect, and a "panic" for stuck keys.
        if (e.down) { releaseAll(); resendAll(); }
        sendOsc("/toga_connection", 1.0f);
      }
    });
  }
}

// Send changed LEDs, paced so a full redraw doesn't flood the Wi-Fi queue.
static void pushLeds() {
  static uint32_t lastSend = 0, lastRefresh = 0;
  static int cursor = 0, refresh = 0;
  if (!haveIpad) return;
  const uint32_t now = millis();
  // UDP can drop packets: quietly resend one LED every 20 ms (all in 2.6 s).
  if (now - lastRefresh >= 20) {
    lastRefresh = now;
    shown[refresh] = -1;
    refresh = (refresh + 1) % KEYS;
  }
  if (now - lastSend < 5) return;
  lastSend = now;
  int budget = 8;
  for (int n = 0; n < KEYS && budget; n++) {
    const int i = cursor;
    cursor = (cursor + 1) % KEYS;
    if (held[i] || shown[i] == int8_t(led[i])) continue;
    char addr[24];
    snprintf(addr, sizeof(addr), "/togagrid/%d", i + 1);
    sendOsc(addr, led[i] / 15.0f);
    shown[i] = led[i];
    budget--;
  }
}

// ---------- status page ----------
static void statusPage() {
  char s[320];
  snprintf(s, sizeof(s),
           "uptime_s %lu\nusb_mounted %d\nsize_queries %lu\nled_frames %lu\n"
           "key_events %lu\nkeys_dropped %lu\nosc_messages %lu\nipad %s\n",
           (unsigned long)(millis() / 1000), tud_mounted() ? 1 : 0,
           (unsigned long)parser.sizeQueries, (unsigned long)parser.ledFrames,
           (unsigned long)keyEvents, (unsigned long)tx.dropped,
           (unsigned long)oscPackets,
           haveIpad ? ipad.toString().c_str() : "-");
  web.send(200, "text/plain", s);
}

void setup() {
  Serial.begin(115200);       // debug log on the UART port
  resendAll();

  teletype.setRxBufferSize(1024);
  teletype.begin();
  USB.productName("esp32-osc-grid");
  USB.begin();

#if USE_ACCESS_POINT
  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t) { stationLeft = true; },
               ARDUINO_EVENT_WIFI_AP_STADISCONNECTED);
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, AP_PASSWORD, AP_CHANNEL);
  Serial.print("AP IP: ");
  Serial.println(WiFi.softAPIP());
#else
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(STA_SSID, STA_PASSWORD);
#endif
  WiFi.setSleep(false);       // modem sleep adds latency
  WiFi.setTxPower(WIFI_TX_POWER);

  udp.begin(OSC_LISTEN_PORT);
  web.on("/", statusPage);
  web.begin();
}

void loop() {
  if (stationLeft) {          // iPad dropped off: don't leave keys stuck
    stationLeft = false;
    releaseAll();
    haveIpad = false;
  }
#if !USE_ACCESS_POINT
  static bool wasUp = false;
  const bool up = WiFi.status() == WL_CONNECTED;
  if (up && !wasUp) {
    udp.begin(OSC_LISTEN_PORT);
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());
  }
  if (!up && wasUp) releaseAll();
  wasUp = up;
#endif

  readUsb();
  readOsc();

  pumpUsbTx();
  pushLeds();
  web.handleClient();
  delay(1);
}
