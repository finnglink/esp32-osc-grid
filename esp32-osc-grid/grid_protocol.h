// Pure protocol code (no Arduino dependencies), so it can be tested on a PC.
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

namespace grid {

constexpr int COLS = 16, ROWS = 8, KEYS = COLS * ROWS;

// ---------- Teletype -> bridge (monome "mext" serial protocol) ----------
struct MextParser {
  uint8_t buf[35];
  uint8_t len = 0;
  uint32_t ledFrames = 0, sizeQueries = 0;

  void reset() { len = 0; }
  bool midFrame() const { return len != 0; }

  // Returns true when Teletype asked for the grid size.
  bool feed(uint8_t b, uint8_t led[KEYS]) {
    if (len == 0) {
      if (b == 0x00 || b == 0x05) { sizeQueries++; return true; }
      if (b == 0x1A) buf[len++] = b;   // level map; anything else is ignored
      return false;
    }
    buf[len++] = b;
    if (len < sizeof(buf)) return false;
    len = 0;
    ledFrames++;
    const int xo = buf[1], yo = buf[2];
    for (int row = 0; row < 8; row++) {
      for (int col = 0; col < 8; col++) {
        const uint8_t packed = buf[3 + row * 4 + col / 2];
        const uint8_t level = (col & 1) ? (packed & 0x0F) : (packed >> 4);
        const int x = xo + col, y = yo + row;
        // Teletype also sends the rows 8..15 on a 128 grid: drop them.
        if (x < COLS && y < ROWS) led[y * COLS + x] = level;
      }
    }
    return false;
  }
};

// ---------- bridge -> Teletype ----------
// Only whole 3-byte messages are queued.
struct TxQueue {
  static constexpr int SIZE = 300;
  uint8_t msg[SIZE][3];
  int head = 0, count = 0;
  uint32_t dropped = 0;

  void clear() { head = count = 0; }
  bool push(uint8_t a, uint8_t b, uint8_t c) {
    if (count == SIZE) { dropped++; return false; }
    uint8_t *m = msg[(head + count) % SIZE];
    m[0] = a; m[1] = b; m[2] = c;
    count++;
    return true;
  }
  const uint8_t *front() const { return count ? msg[head] : nullptr; }
  void pop() { if (count) { head = (head + 1) % SIZE; count--; } }
};

// ---------- toga OSC ----------
// toga numbers its buttons 1..128, row by row (see togagrid.lua).
enum class OscKind { Key, Connect };
struct OscEvent { OscKind kind; int index; bool down; };  // index is 0-based

inline uint32_t be32(const uint8_t *p) {
  return (uint32_t(p[0]) << 24) | (uint32_t(p[1]) << 16) | (uint32_t(p[2]) << 8) | p[3];
}

// Length of a NUL-terminated, 4-byte padded OSC string, or 0 if malformed.
inline size_t oscStrLen(const uint8_t *p, size_t n) {
  const void *z = memchr(p, 0, n);
  if (!z) return 0;
  const size_t padded = ((static_cast<const uint8_t *>(z) - p) + 4) & ~size_t(3);
  return padded <= n ? padded : 0;
}

template <typename F>
void parseOsc(const uint8_t *p, size_t n, F &&emit, int depth = 0) {
  if (n >= 16 && memcmp(p, "#bundle", 8) == 0) {
    size_t i = 16;
    while (depth < 3 && i + 4 <= n) {
      const uint32_t size = be32(p + i);
      i += 4;
      if (size > n - i) return;
      parseOsc(p + i, size, emit, depth + 1);
      i += size;
    }
    return;
  }
  const size_t a = oscStrLen(p, n);
  if (!a) return;
  const char *addr = reinterpret_cast<const char *>(p);
  const size_t t = oscStrLen(p + a, n - a);
  if (!t || p[a] != ',') return;
  const char type = static_cast<char>(p[a + 1]);
  float value = 0;
  if (type == 'f' || type == 'i') {
    if (n - a - t < 4) return;
    const uint32_t raw = be32(p + a + t);
    if (type == 'f') memcpy(&value, &raw, 4);
    else value = static_cast<float>(static_cast<int32_t>(raw));
  } else if (type == 'T') value = 1;
  else if (type != 'F') return;

  if (strcmp(addr, "/toga_connection") == 0) {
    emit(OscEvent{OscKind::Connect, 0, value >= 0.5f});
  } else if (strncmp(addr, "/togagrid/", 10) == 0) {
    char *end = nullptr;
    const long i = strtol(addr + 10, &end, 10);
    if (end != addr + 10 && *end == 0 && i >= 1 && i <= KEYS)
      emit(OscEvent{OscKind::Key, int(i - 1), value >= 0.5f});
  }
}

// Builds "<addr> ,f <value>". out must hold at least 32 bytes.
inline size_t buildOscFloat(uint8_t *out, const char *addr, float value) {
  const size_t a = (strlen(addr) + 4) & ~size_t(3);
  memset(out, 0, a + 8);
  memcpy(out, addr, strlen(addr));
  out[a] = ',';
  out[a + 1] = 'f';
  uint32_t raw;
  memcpy(&raw, &value, 4);
  for (int i = 0; i < 4; i++) out[a + 4 + i] = uint8_t(raw >> (24 - 8 * i));
  return a + 8;
}

}  // namespace grid
