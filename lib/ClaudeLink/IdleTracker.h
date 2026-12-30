#pragma once
#include <cstdint>

#include "WaitTracker.h"

// 「すべてのセッションが止まり、次の指示を待っていた時間」(指示待ち)を測る。
// 届くのは件数だけなので、ほかのセッションが動いている間の指示待ちはわからない。
// つないだ時点で止まっていた場合は、作業のあとの待ちなのか、使っていないだけなのか
// 区別できないので、一度作業を見るまでは測らない。
class IdleTracker {
 public:
  // これより短い区切りは、続けて動いただけとみなして記録しない。
  static constexpr uint32_t kMinMs = 2000;

  // 記録する指示待ちが終わったときに true を返す(長さは lastMs())。
  bool update(int running, int waiting, uint32_t now) {
    const bool busy = running > 0 || waiting > 0;
    if (!busy && !_seenBusy) return false;
    _seenBusy = true;
    return _wait.update(busy ? 0 : 1, now) && _wait.lastMs() >= kMinMs;
  }

  void disconnected() {
    _wait.disconnected();
    _seenBusy = false;
  }

  bool active() const { return _wait.active(); }
  uint32_t currentMs(uint32_t now) const { return _wait.currentMs(now); }
  uint32_t lastMs() const { return _wait.lastMs(); }
  unsigned unknownCount() const { return _wait.unknownCount(); }

 private:
  WaitTracker _wait;
  bool _seenBusy = false;
};
