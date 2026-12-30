#pragma once
#include <cstdint>

#include "DeviceState.h"
#include "WaitLog.h"

// 画面に出す内容。ここに会話やコマンドの中身は入れない。
struct View {
  State state = State::Disconnected;
  bool linked = false;       // BLEはつながったが、まだ状態が届いていない
  bool recordOnly = false;
  bool storageError = false;
  uint32_t passkey = 0;
  int total = 0;
  int running = 0;
  int waiting = 0;
  uint32_t currentMs = 0;
  bool partial = false;      // 途中から測った待ち(実際はもっと長い)
  bool idleActive = false;   // 指示待ちを計測中
  uint32_t idleMs = 0;
  waitlog::DaySummary today;      // 確認待ち
  waitlog::DaySummary todayIdle;  // 指示待ち
  int battery = -1;
  bool usb = false;
  const char* note = "";     // 上の中央に出す短い印(「音なし」など)
  const char* toast = nullptr;  // 設定を変えたときに重ねて出す文
  int32_t clockSec = -1;     // 現地時間の0時からの秒数。わからなければ -1
};

namespace screen {

bool begin();
void draw(const View& v);
void dump();  // 今の画面の画素を、16進数でシリアルに出す(開発用)

}  // namespace screen
