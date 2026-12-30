#include "Alert.h"

#include <M5Unified.h>

namespace alert {
namespace {

struct Step {
  uint16_t freq;  // 0なら無音
  uint16_t ms;    // 0なら終わり
  bool vibrate;
};

constexpr Step kWait[] = {{880, 150, true}, {0, 80, false}, {1175, 250, true}, {0, 0, false}};
constexpr Step kDone[] = {{1047, 90, false}, {1319, 90, false}, {1568, 160, false}, {0, 0, false}};
constexpr Step kSample[] = {{1175, 150, true}, {0, 0, false}};

constexpr uint8_t kVolume[kSoundLevels] = {0, 60, 120, 220};
constexpr uint8_t kVibration[kVibLevels] = {0, 130, 255};

int soundLevel = 1;
int vibLevel = 1;
const Step* step = nullptr;
uint32_t stepStart = 0;

void enter(const Step* s) {
  step = s->ms ? s : nullptr;
  stepStart = millis();
  M5.Power.setVibration(step && step->vibrate ? kVibration[vibLevel] : 0);
  if (step && step->freq && soundLevel) M5.Speaker.tone(step->freq, step->ms);
}

}  // namespace

void setLevels(int sound, int vibration) {
  soundLevel = sound;
  vibLevel = vibration;
  M5.Speaker.setVolume(kVolume[sound]);
}

void playWait() { enter(kWait); }
void playDone() { enter(kDone); }
void playSample() { enter(kSample); }

void stop() {
  if (!step) return;
  step = nullptr;
  M5.Speaker.stop();
  M5.Power.setVibration(0);
}

void update() {
  if (step && millis() - stepStart >= step->ms) enter(step + 1);
}

}  // namespace alert
