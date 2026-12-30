#pragma once
#include <cstdint>

// 音と振動。鳴らしている間も、ほかの処理を止めない。
namespace alert {

constexpr int kSoundLevels = 4;  // なし、小、中、大
constexpr int kVibLevels = 3;    // なし、弱、強

void setLevels(int sound, int vibration);
void playWait();
void playDone();
void playSample();  // 設定を変えたときの試し鳴らし
void stop();
void update();  // loop() から毎回呼ぶ

}  // namespace alert
