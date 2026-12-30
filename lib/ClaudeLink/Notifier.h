#pragma once
#include <cstdint>

#include "DeviceState.h"

// いつ知らせるかを決める。音や振動の出し方は扱わない。
class Notifier {
 public:
  enum class Event { None, WaitAlert, DoneChime, Stop };

  // すぐに許可した場合は鳴らさないよう、少し待ってから知らせる。
  static constexpr uint32_t kFirstMs = 3000;
  static constexpr uint32_t kRepeatMs = 30000;

  // quiet: 裏返して消音中、または記録モード。
  Event update(State state, int waiting, bool quiet, uint32_t now) {
    Event e = Event::None;
    if (state == State::Waiting) {
      if (!_waiting || (_acked && waiting > _count)) {  // 新しい待ちが増えたら、もう一度知らせる
        _waiting = true;
        _acked = false;
        _next = now + kFirstMs;
      }
      _count = waiting;
      if (quiet && !_quiet) e = Event::Stop;
      if (!_acked && (int32_t)(now - _next) >= 0) {
        _next = now + kRepeatMs;
        if (!quiet) e = Event::WaitAlert;
      }
    } else {
      if (_waiting) e = Event::Stop;
      _waiting = _acked = false;
      _count = 0;
      if (state == State::Done && _state != State::Done && !quiet) e = Event::DoneChime;
    }
    _state = state;
    _quiet = quiet;
    return e;
  }

  // 気づいたことを伝える。鳴らす予定だった通知を止めたら true。
  bool acknowledge() {
    if (!_waiting || _acked) return false;
    return _acked = true;
  }

 private:
  State _state = State::Disconnected;
  bool _waiting = false;
  bool _acked = false;
  bool _quiet = false;
  int _count = 0;
  uint32_t _next = 0;
};

// 加速度のZ軸(画面が上のとき約+1g)から、裏返しを判定する。
// 持ち上げただけで切り替わらないよう、同じ向きが続いたときだけ変える。
class FlipDetector {
 public:
  static constexpr uint32_t kDownMs = 800;
  static constexpr uint32_t kUpMs = 400;

  bool update(float z, uint32_t now) {
    const bool candidate = _down ? z < -0.4f : z < -0.7f;
    if (candidate == _down) {
      _changing = false;
    } else if (!_changing) {
      _changing = true;
      _since = now;
    } else if (now - _since >= (candidate ? kDownMs : kUpMs)) {
      _down = candidate;
      _changing = false;
    }
    return _down;
  }
  bool down() const { return _down; }
  // 裏返している途中も含む。画面が机に触れて、誤ってタッチになるのを防ぐ。
  bool ignoreTouch() const { return _down || _changing; }

 private:
  bool _down = false;
  bool _changing = false;
  uint32_t _since = 0;
};
