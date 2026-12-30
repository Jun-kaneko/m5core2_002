// Claude Codeの状態を表示し、確認待ちと指示待ちで止まっていた時間(待たせ時間)を測って記録する。
// 会話やコマンドの内容はログに出さない。出すのは件数、ツール名、項目名、サイズだけ。
#include <ArduinoJson.h>
#include <M5Unified.h>
#include <sys/time.h>

#include "Alert.h"
#include "BleLink.h"
#include "IdleTracker.h"
#include "LineBuffer.h"
#include "Notifier.h"
#include "Protocol.h"
#include "Screen.h"
#include "Storage.h"
#include "WaitTracker.h"

namespace {

constexpr char kName[] = "Claude-Core2";
constexpr uint32_t kSnapshotTimeoutMs = 30000;  // 仕様: 約30秒届かなければ切断とみなす

LineBuffer lines(12 * 1024);
WaitTracker waits;       // 確認待ち
IdleTracker idles;       // 指示待ち
claude::Message snapshot;
bool hasSnapshot = false;
uint32_t lastSnapshotAt = 0;
unsigned turns = 0;
unsigned invalid = 0;

DeviceState deviceState;
waitlog::DaySummary today;      // 確認待ち
waitlog::DaySummary todayIdle;  // 指示待ち
bool storageOk = false;
uint32_t peekUntil = 0;  // 記録モードで、画面を一時的に点けておく時刻
bool peeking = false;

Notifier notifier;
FlipDetector flip;
State state = State::Disconnected;
const char* toast = nullptr;
uint32_t toastAt = 0;
constexpr const char* kSoundNames[alert::kSoundLevels] = {"音: なし", "音: 小", "音: 中", "音: 大"};
constexpr const char* kVibNames[alert::kVibLevels] = {"振動: なし", "振動: 弱", "振動: 強"};

constexpr uint8_t kBrightness = 128;
constexpr uint32_t kPeekMs = 5000;
constexpr time_t kValidEpoch = 1767225600;  // 2026-01-01。これより前なら時計が合っていない

bool clockValid() { return time(nullptr) >= kValidEpoch; }

// PCから届いた時刻に合わせる。RTCにはUTCで入れ、電源を切っても時計が続くようにする。
void setClock(int64_t epoch, int32_t tzOffset) {
  if (epoch < kValidEpoch) return;
  const timeval tv = {(time_t)epoch, 0};
  settimeofday(&tv, nullptr);
  const time_t t = (time_t)epoch;
  tm utc;
  gmtime_r(&t, &utc);
  M5.Rtc.setDateTime(&utc);
  storage::setTzOffset(tzOffset);
  today.day = -1;  // 集計し直す
}

// 日付が変わったら、その日の集計に切り替える。
void refreshToday() {
  if (!clockValid()) return;
  const int32_t day = waitlog::localDay(time(nullptr), storage::tzOffset());
  if (day == today.day) return;
  today = storage::summarize(day, storage::tzOffset(), false);
  todayIdle = storage::summarize(day, storage::tzOffset(), true);
}

void saveWait(uint32_t durationMs, bool unknown, bool instruction) {
  refreshToday();
  WaitRecord r;
  r.startEpoch = clockValid() ? (uint32_t)(time(nullptr) - durationMs / 1000) : 0;
  r.durationMs = durationMs;
  r.recordOnly = storage::recordOnly();
  r.unknown = unknown;
  r.instruction = instruction;
  storageOk = storage::append(r);
  waitlog::DaySummary& sum = instruction ? todayIdle : today;
  sum.add(r, storage::tzOffset());
  Serial.printf("[%lu] saved=%d kind=%s wait=%lu ms unknown=%d today=%lu ms / %lu\n", millis(),
                storageOk, instruction ? "instruction" : "confirm", (unsigned long)durationMs, unknown,
                (unsigned long)sum.totalMs, (unsigned long)sum.count);
}

// 長さのわからない待ちが新しく見つかっていたら、回数だけ残す。
void saveUnknownWaits() {
  static unsigned saved = 0;
  static unsigned savedIdle = 0;
  for (; saved < waits.unknownCount(); ++saved) saveWait(0, true, false);
  for (; savedIdle < idles.unknownCount(); ++savedIdle) saveWait(0, true, true);
}

void sendAck(const std::string& cmd, bool ok) {
  JsonDocument doc;
  doc["ack"] = cmd;
  doc["ok"] = ok;
  doc["n"] = 0;
  std::string out;
  serializeJson(doc, out);
  ble::send(out);
}

void sendStatus() {
  JsonDocument doc;
  doc["ack"] = "status";
  doc["ok"] = true;
  JsonObject data = doc["data"].to<JsonObject>();
  data["name"] = kName;
  data["sec"] = ble::secure();
  data["bat"]["pct"] = M5.Power.getBatteryLevel();
  data["bat"]["mV"] = M5.Power.getBatteryVoltage();
  data["bat"]["mA"] = M5.Power.getBatteryCurrent();
  data["bat"]["usb"] = M5.Power.getVBUSVoltage() > 4000;
  data["sys"]["up"] = millis() / 1000;
  data["sys"]["heap"] = ESP.getFreeHeap();
  // このアプリでは使わない項目だが、欠けるとClaudeアプリが応答全体を拒否する。
  for (const char* key : {"appr", "deny", "vel", "nap", "lvl"}) data["stats"][key] = 0;
  std::string out;
  serializeJson(doc, out);
  ble::send(out);
}

// 最上位の項目名だけを並べる(値は出さない)。仕様書との違いを見つけるため。
void logKeys(const char* label, const std::string& line) {
  JsonDocument doc;
  if (deserializeJson(doc, line)) return;
  Serial.printf("[%lu] %s bytes=%u keys=", millis(), label, (unsigned)line.size());
  for (JsonPair kv : doc.as<JsonObject>()) Serial.printf("%s,", kv.key().c_str());
  Serial.println();
}

void handleSnapshot(const claude::Message& m, const std::string& line) {
  const bool changed = !hasSnapshot || m.total != snapshot.total || m.running != snapshot.running ||
                       m.waiting != snapshot.waiting || m.hasPrompt != snapshot.hasPrompt ||
                       m.tool != snapshot.tool;
  if (!hasSnapshot) logKeys("first snapshot", line);
  if (changed) {
    Serial.printf("[%lu] total=%d running=%d waiting=%d prompt=%d tool=%s\n", millis(), m.total,
                  m.running, m.waiting, m.hasPrompt, m.tool.c_str());
  }
  snapshot = m;
  hasSnapshot = true;
  lastSnapshotAt = millis();
  if (waits.update(m.waiting, millis())) saveWait(waits.lastMs(), false, false);
  if (idles.update(m.running, m.waiting, millis())) saveWait(idles.lastMs(), false, true);
  saveUnknownWaits();
}

void handleLine(const std::string& line) {
  const claude::Message m = claude::parse(line);
  switch (m.type) {
    case claude::MsgType::Snapshot:
      handleSnapshot(m, line);
      break;
    case claude::MsgType::Turn:
      ++turns;
      Serial.printf("[%lu] turn #%u bytes=%u\n", millis(), turns, (unsigned)line.size());
      break;
    case claude::MsgType::Time:
      Serial.printf("[%lu] time received tz=%ld\n", millis(), (long)m.tzOffset);
      setClock(m.epoch, m.tzOffset);
      break;
    case claude::MsgType::Command:
      if (m.cmd == "status") {
        static unsigned polls = 0;
        if (polls++ == 0) Serial.printf("[%lu] first status poll\n", millis());
        sendStatus();
        break;
      }
      Serial.printf("[%lu] cmd=%s\n", millis(), m.cmd.c_str());
      if (m.cmd == "name" || m.cmd == "owner") {
        sendAck(m.cmd, true);
      } else if (m.cmd == "unpair") {
        sendAck(m.cmd, true);
        M5.delay(200);
        ble::forgetAll();
      }
      // char_begin には応答しない。仕様では、これでファイル転送を断れる。
      break;
    case claude::MsgType::Unknown:
      logKeys("unknown message", line);
      break;
    case claude::MsgType::Invalid:
      ++invalid;
      Serial.printf("[%lu] invalid json bytes=%u (count=%u)\n", millis(), (unsigned)line.size(), invalid);
      break;
  }
}

View currentView() {
  static uint32_t lastPower = 0;
  static int battery = -1;
  static bool usb = false;
  if (battery < 0 || millis() - lastPower >= 10000) {
    lastPower = millis();
    battery = M5.Power.getBatteryLevel();
    usb = M5.Power.getVBUSVoltage() > 4000;
  }
  View v;
  v.state = state;
  const bool noSound = storage::soundLevel() == 0;
  const bool noVib = storage::vibrationLevel() == 0;
  v.note = noSound && noVib ? "通知なし" : noSound ? "音なし" : "";
  if (toast && millis() - toastAt >= 1500) toast = nullptr;
  v.toast = toast;
  v.linked = ble::secure();
  v.recordOnly = storage::recordOnly();
  v.storageError = !storageOk;
  v.passkey = ble::passkey();
  v.total = snapshot.total;
  v.running = snapshot.running;
  v.waiting = snapshot.waiting;
  v.currentMs = waits.currentMs(millis());
  v.partial = waits.partial();
  v.idleActive = idles.active();
  v.idleMs = idles.currentMs(millis());
  v.today = today;
  v.todayIdle = todayIdle;
  v.battery = battery;
  v.usb = usb;
  if (clockValid()) v.clockSec = (int32_t)((time(nullptr) + storage::tzOffset()) % 86400);
  return v;
}

void peek() {
  peeking = true;
  peekUntil = millis() + kPeekMs;
}

void toggleRecordOnly() {
  storage::setRecordOnly(!storage::recordOnly());
  Serial.printf("[%lu] recordOnly=%d\n", millis(), storage::recordOnly());
  peek();
}

void changeLevels(int sound, int vibration) {
  const bool soundChanged = sound != storage::soundLevel();
  storage::setLevels(sound, vibration);
  alert::setLevels(sound, vibration);
  toast = soundChanged ? kSoundNames[sound] : kVibNames[vibration];
  toastAt = millis();
  alert::playSample();
  Serial.printf("[%lu] sound=%d vibration=%d\n", millis(), sound, vibration);
}

void handleTouch() {
  static bool held = false;
  static bool consumed = false;  // 通知を止めるために触れた。設定の操作とはみなさない
  if (flip.ignoreTouch()) return;
  if (M5.Touch.getCount() && M5.Touch.getDetail().wasPressed()) {
    consumed = notifier.acknowledge() || state == State::Done;
    if (consumed) {
      alert::stop();
      Serial.printf("[%lu] acknowledged\n", millis());
    }
    deviceState.acknowledge();
    peek();
  }
  if (M5.BtnB.pressedFor(2000)) {
    if (!held) toggleRecordOnly();
    held = true;
  } else if (!M5.BtnB.isPressed()) {
    held = false;
  }
  if (consumed || storage::recordOnly()) return;
  if (M5.BtnA.wasClicked()) {
    changeLevels((storage::soundLevel() + 1) % alert::kSoundLevels, storage::vibrationLevel());
  } else if (M5.BtnC.wasClicked()) {
    changeLevels(storage::soundLevel(), (storage::vibrationLevel() + 1) % alert::kVibLevels);
  }
}

void updateFlip() {
  static uint32_t last = 0;
  if (!M5.Imu.isEnabled() || millis() - last < 100) return;
  last = millis();
  M5.Imu.update();
  const bool was = flip.down();
  if (flip.update(M5.Imu.getImuData().accel.z, millis()) != was) {
    Serial.printf("[%lu] faceDown=%d\n", millis(), flip.down());
  }
}

void updateAlerts() {
  state = deviceState.update(ble::secure() && hasSnapshot, snapshot.running, snapshot.waiting, millis());
  const bool quiet = flip.down() || storage::recordOnly();
  const Notifier::Event e = notifier.update(state, snapshot.waiting, quiet, millis());
  if (e == Notifier::Event::WaitAlert) alert::playWait();
  if (e == Notifier::Event::DoneChime) alert::playDone();
  if (e == Notifier::Event::Stop) alert::stop();
  if (e != Notifier::Event::None) Serial.printf("[%lu] notify event=%d\n", millis(), (int)e);
  alert::update();
}

// 開発用。画面の見本(0〜7)と今の画面(s)の画素、記録のCSV(x)、加速度(i)をシリアルに出す。
// a と d は通知の試し鳴らし、r は記録モードの切り替え。
// 見本を出しても、記録には影響しない。
void handleSerial() {
  const int c = Serial.read();
  if (c == 'x') storage::exportCsv();
  if (c == 'r') toggleRecordOnly();
  if (c == 'a') alert::playWait();
  if (c == 'd') alert::playDone();
  if (c == 'i') {
    const auto a = M5.Imu.getImuData().accel;
    Serial.printf("IMU:type=%d x=%.2f y=%.2f z=%.2f down=%d\n", (int)M5.Imu.getType(), a.x, a.y, a.z, flip.down());
  }
  if (c != 's' && (c < '0' || c > '7')) return;
  View v = currentView();
  if (c != 's') {
    v.recordOnly = v.partial = v.storageError = false;
    v.passkey = 0;
    v.toast = nullptr;
    v.note = "";
    v.clockSec = 13 * 3600 + 5 * 60;
    v.battery = 82;
    v.usb = false;
    v.total = 3;
    v.running = 2;
    v.waiting = 1;
    v.currentMs = 83000;
    v.today.totalMs = 754000;
    v.today.count = 9;
    v.today.longestMs = 182000;
    v.today.unknown = 0;
    v.idleActive = true;
    v.idleMs = 45000;
    v.todayIdle.totalMs = 2712000;
    v.todayIdle.count = 14;
    v.todayIdle.longestMs = 1103000;
    switch (c) {
      case '0': v.state = State::Disconnected; v.linked = false; break;
      case '1': v.state = State::Idle; break;
      case '2': v.state = State::Working; break;
      case '3': v.state = State::Waiting; break;
      case '4': v.state = State::Done; break;
      case '5': v.passkey = 123456; break;
      case '6': v.recordOnly = true; break;
      case '7':
        v.state = State::Waiting;
        v.partial = true;
        v.currentMs = 4983000;
        v.today.totalMs = 40000000;
        v.today.count = 123;
        v.today.longestMs = 39000000;
        v.todayIdle = v.today;
        break;
    }
  }
  screen::draw(v);
  screen::dump();
}

void updateScreen() {
  static int brightness = -1;
  if (peeking && (int32_t)(millis() - peekUntil) >= 0) peeking = false;
  const View v = currentView();
  // 記録モードと、裏返している間は画面を消す。ペアリングの番号だけは出す。
  const bool on = !flip.down() && (!v.recordOnly || peeking || v.passkey);
  if (on) screen::draw(v);
  const int want = on ? kBrightness : 0;
  if (want != brightness) {
    brightness = want;
    M5.Display.setBrightness(want);
  }
}

}  // namespace

void setup() {
  auto cfg = M5.config();
  cfg.serial_baudrate = 115200;
  M5.begin(cfg);
  if (!M5.Rtc.getVoltLow()) M5.Rtc.setSystemTimeFromRtc();
  storageOk = storage::begin();
  alert::setLevels(storage::soundLevel(), storage::vibrationLevel());
  today.day = -1;
  refreshToday();
  if (!screen::begin()) Serial.println("screen buffer failed");
  peek();
  ble::begin(kName);
  updateScreen();
  Serial.printf("[%lu] ready heap=%u storage=%d clock=%d today=%lu ms / %lu recordOnly=%d\n", millis(),
                ESP.getFreeHeap(), storageOk, clockValid(), (unsigned long)today.totalMs,
                (unsigned long)today.count, storage::recordOnly());
}

void loop() {
  M5.update();
  updateFlip();
  handleTouch();
  handleSerial();
  refreshToday();

  std::string line;
  for (int c = ble::read(); c >= 0; c = ble::read()) {
    if (lines.push((char)c, line)) handleLine(line);
  }

  static bool wasSecure = false;
  const bool stale = hasSnapshot && millis() - lastSnapshotAt > kSnapshotTimeoutMs;
  if ((wasSecure && !ble::secure()) || stale) {
    if (stale) Serial.printf("[%lu] no snapshot for 30s\n", millis());
    waits.disconnected();
    idles.disconnected();
    saveUnknownWaits();
    hasSnapshot = false;
    lines.reset();
  }
  wasSecure = ble::secure();
  updateAlerts();

  static uint32_t lastDraw = 0;
  if (millis() - lastDraw >= 250) {
    lastDraw = millis();
    updateScreen();
  }

  static uint32_t lastHealth = 0;
  if (millis() - lastHealth >= 60000) {
    lastHealth = millis();
    Serial.printf("[%lu] health heap=%u min=%u lost=%u dropped=%u\n", millis(), ESP.getFreeHeap(),
                  ESP.getMinFreeHeap(), ble::overflowBytes(), lines.dropped());
    Serial.printf("[%lu] state secure=%d snapshot=%d age=%lu total=%d running=%d waiting=%d turns=%u\n",
                  millis(), ble::secure(), hasSnapshot,
                  hasSnapshot ? (unsigned long)(millis() - lastSnapshotAt) : 0UL, snapshot.total,
                  snapshot.running, snapshot.waiting, turns);
  }
  M5.delay(5);
}
