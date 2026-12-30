#pragma once
#include <cstddef>
#include <cstdint>

// 確認待ち、または指示待ち1回分の記録。中央値をあとで計算できるよう、合計ではなく1回ずつ残す。
struct WaitRecord {
  uint32_t startEpoch = 0;  // 始まった時刻(UTC、秒)
  uint32_t durationMs = 0;
  bool recordOnly = false;  // 記録モード中の待ち
  bool unknown = false;     // 長さがわからない待ち
  bool instruction = false; // 指示待ち。false なら確認待ち(001の記録はすべてこちら)
};

namespace waitlog {

constexpr size_t kRecordSize = 12;
constexpr uint8_t kMagic = 0xC2;

inline uint16_t checksum(const uint8_t* p) {
  uint16_t s = 0x5A5A;
  for (size_t i = 0; i < kRecordSize; ++i) {
    if (i == 2 || i == 3) continue;  // チェックサム自身の場所
    s = (uint16_t)(((s << 5) | (s >> 11)) ^ p[i]);
  }
  return s;
}

inline void put32(uint8_t* p, uint32_t v) {
  for (int i = 0; i < 4; ++i) p[i] = (uint8_t)(v >> (8 * i));
}
inline uint32_t get32(const uint8_t* p) {
  return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

inline void encode(const WaitRecord& r, uint8_t* p) {
  p[0] = kMagic;
  p[1] = (r.recordOnly ? 1 : 0) | (r.unknown ? 2 : 0) | (r.instruction ? 4 : 0);
  put32(p + 4, r.startEpoch);
  put32(p + 8, r.durationMs);
  const uint16_t c = checksum(p);
  p[2] = (uint8_t)c;
  p[3] = (uint8_t)(c >> 8);
}

// 壊れた記録なら false。
inline bool decode(const uint8_t* p, WaitRecord& r) {
  if (p[0] != kMagic || checksum(p) != (uint16_t)(p[2] | p[3] << 8)) return false;
  r.recordOnly = p[1] & 1;
  r.unknown = p[1] & 2;
  r.instruction = p[1] & 4;
  r.startEpoch = get32(p + 4);
  r.durationMs = get32(p + 8);
  return true;
}

// 現地時間での日付番号(1970-01-01が0)。
inline int32_t localDay(int64_t epoch, int32_t tzOffset) {
  const int64_t t = epoch + tzOffset;
  return (int32_t)(t >= 0 ? t / 86400 : (t - 86399) / 86400);
}

// これより長い指示待ちは、席を外していたとみなして合計に入れない(記録には残す)。
constexpr uint32_t kAwayMs = 30 * 60 * 1000;

// 1日分の集計。確認待ちと指示待ちは別々に集計する。日をまたいだ待ちは、始まった日に入れる。
struct DaySummary {
  bool instruction = false;
  int32_t day = 0;
  uint32_t totalMs = 0;
  uint32_t longestMs = 0;
  uint32_t count = 0;
  uint32_t unknown = 0;
  uint32_t away = 0;

  void add(const WaitRecord& r, int32_t tzOffset) {
    if (r.instruction != instruction || localDay(r.startEpoch, tzOffset) != day) return;
    if (r.unknown) {
      ++unknown;
      return;
    }
    if (r.instruction && r.durationMs > kAwayMs) {
      ++away;
      return;
    }
    totalMs += r.durationMs;
    if (r.durationMs > longestMs) longestMs = r.durationMs;
    ++count;
  }
};

}  // namespace waitlog
