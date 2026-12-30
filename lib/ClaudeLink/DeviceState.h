#pragma once
#include <cstdint>

enum class State { Disconnected, Idle, Working, Waiting, Done };

// 届いた件数から、画面に出す状態を決める。
// 確認待ちの間は running も1以上なので、waiting を先に見る。
// 「完了」を示す項目は届かないので、running が0に戻ったことで判断する。
class DeviceState {
 public:
  static constexpr uint32_t kDoneMs = 60000;  // 「終わりました」を出しておく時間

  State update(bool connected, int running, int waiting, uint32_t now) {
    if (!connected) {
      _busy = _done = false;
      return State::Disconnected;
    }
    if (waiting > 0 || running > 0) {
      _busy = true;
      _done = false;
      return waiting > 0 ? State::Waiting : State::Working;
    }
    if (_busy) {
      _busy = false;
      _done = true;
      _doneAt = now;
    }
    if (_done && now - _doneAt >= kDoneMs) _done = false;
    return _done ? State::Done : State::Idle;
  }

  void acknowledge() { _done = false; }

 private:
  bool _busy = false;
  bool _done = false;
  uint32_t _doneAt = 0;
};
