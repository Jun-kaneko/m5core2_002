#include "Storage.h"

#include <Arduino.h>
#include <LittleFS.h>
#include <Preferences.h>

namespace storage {
namespace {

constexpr char kPath[] = "/waits.bin";
Preferences prefs;
bool ready = false;
bool recordOnlyFlag = false;
int32_t tz = 0;
int sound = 1;
int vibration = 1;

template <typename F>
void forEach(F&& f) {
  if (!ready) return;
  File file = LittleFS.open(kPath, "r");
  if (!file) return;
  uint8_t buf[waitlog::kRecordSize];
  WaitRecord r;
  while (file.read(buf, sizeof(buf)) == sizeof(buf)) f(waitlog::decode(buf, r), r);
}

}  // namespace

bool begin() {
  prefs.begin("claudewait", false);
  recordOnlyFlag = prefs.getBool("recordOnly", false);
  tz = prefs.getInt("tz", 0);
  sound = constrain(prefs.getInt("sound", 1), 0, 3);
  vibration = constrain(prefs.getInt("vib", 1), 0, 2);

  ready = LittleFS.begin(false);
  // 初期化するのは、このアプリで一度も使っていないときだけ。
  // 使い始めたあとに開けなくなっても、記録を消さないよう自動では初期化しない。
  if (!ready && !prefs.getBool("fsReady", false)) ready = LittleFS.begin(true);
  if (!ready) return false;
  if (!prefs.getBool("fsReady", false)) prefs.putBool("fsReady", true);
  if (!LittleFS.exists(kPath)) LittleFS.open(kPath, "w").close();
  return true;
}

bool append(const WaitRecord& r) {
  if (!ready) return false;
  uint8_t buf[waitlog::kRecordSize];
  waitlog::encode(r, buf);
  File file = LittleFS.open(kPath, "a");
  if (!file) return false;
  // 書きかけの記録が残っていたら、区切りがずれないように埋める。
  while (file.size() % sizeof(buf) != 0) {
    if (file.write((uint8_t)0) != 1) return false;
    file.flush();
  }
  const bool ok = file.write(buf, sizeof(buf)) == sizeof(buf);
  file.close();
  return ok;
}

waitlog::DaySummary summarize(int32_t day, int32_t tzOffset, bool instruction) {
  waitlog::DaySummary s;
  s.day = day;
  s.instruction = instruction;
  forEach([&](bool ok, const WaitRecord& r) {
    if (ok) s.add(r, tzOffset);
  });
  return s;
}

void exportCsv() {
  unsigned broken = 0;
  Serial.println("CSV:start_epoch_utc,duration_ms,record_only,unknown,kind");
  forEach([&](bool ok, const WaitRecord& r) {
    if (!ok) {
      ++broken;
      return;
    }
    Serial.printf("CSV:%lu,%lu,%d,%d,%s\n", (unsigned long)r.startEpoch, (unsigned long)r.durationMs,
                  r.recordOnly, r.unknown, r.instruction ? "instruction" : "confirm");
  });
  Serial.printf("CSV:end broken=%u\n", broken);
}

bool recordOnly() { return recordOnlyFlag; }
void setRecordOnly(bool on) {
  recordOnlyFlag = on;
  prefs.putBool("recordOnly", on);
}
int soundLevel() { return sound; }
int vibrationLevel() { return vibration; }
void setLevels(int newSound, int newVibration) {
  if (newSound != sound) prefs.putInt("sound", sound = newSound);
  if (newVibration != vibration) prefs.putInt("vib", vibration = newVibration);
}
int32_t tzOffset() { return tz; }
void setTzOffset(int32_t seconds) {
  if (seconds == tz) return;
  tz = seconds;
  prefs.putInt("tz", seconds);
}

}  // namespace storage
