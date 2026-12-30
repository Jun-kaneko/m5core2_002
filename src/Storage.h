#pragma once
#include <cstdint>

#include "WaitLog.h"

// 待ち時間の記録と設定を、電源を切っても残るように本体へ保存する。
namespace storage {

bool begin();
bool append(const WaitRecord& r);
// 指定した日の集計を、保存した記録から計算し直す。
waitlog::DaySummary summarize(int32_t day, int32_t tzOffset, bool instruction);
// すべての記録をCSVでシリアルに出す(比較計測の集計用)。
void exportCsv();

bool recordOnly();
void setRecordOnly(bool on);
int soundLevel();
int vibrationLevel();
void setLevels(int sound, int vibration);
int32_t tzOffset();
void setTzOffset(int32_t seconds);

}  // namespace storage
