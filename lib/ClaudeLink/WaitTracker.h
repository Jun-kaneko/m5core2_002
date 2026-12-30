#pragma once
#include <cstdint>

// 「1つ以上のセッションが確認待ちだった時間」を測る。
// 複数が同時に待っていても二重に数えない。
// 始まりか終わりを見ていない待ち(途中で切断した、つないだ時点ですでに待っていた)は、
// 長さがわからないので合計には入れず、「不明」として回数だけ数える。
class WaitTracker {
 public:
  // 長さのわかる確認待ちが終わったときに true を返す(長さは lastMs())。
  bool update(int waiting, uint32_t now) {
    const bool first = !_synced;
    _synced = true;
    if (waiting > 0) {
      if (!_active) {
        _active = true;
        _start = now;
        _partial = first;
        if (first && !_cutWhileWaiting) ++_unknown;  // 切断時に数えた待ちの続きなら数えない
      }
      _cutWhileWaiting = false;
      return false;
    }
    _cutWhileWaiting = false;
    if (!_active) return false;
    _active = false;
    if (_partial) return false;
    _last = now - _start;  // 符号なしの引き算なので、millis()が一周しても正しい
    ++_count;
    return true;
  }

  void disconnected() {
    if (_active) {
      if (!_partial) ++_unknown;
      _cutWhileWaiting = true;
    }
    _active = false;
    _synced = false;
  }

  bool active() const { return _active; }
  bool partial() const { return _active && _partial; }  // 実際の待ち時間は表示より長い
  uint32_t currentMs(uint32_t now) const { return _active ? now - _start : 0; }
  uint32_t lastMs() const { return _last; }
  unsigned count() const { return _count; }
  unsigned unknownCount() const { return _unknown; }

 private:
  bool _active = false;
  bool _partial = false;
  bool _synced = false;
  bool _cutWhileWaiting = false;
  uint32_t _start = 0;
  uint32_t _last = 0;
  unsigned _count = 0;
  unsigned _unknown = 0;
};
