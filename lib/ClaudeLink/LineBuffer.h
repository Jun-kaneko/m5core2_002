#pragma once
#include <cstddef>
#include <string>

// 分割されて届くバイト列を、改行区切りの1行にまとめる。
// 上限を超えた行は壊れたJSONになるので、次の改行まで丸ごと捨てる。
class LineBuffer {
 public:
  explicit LineBuffer(size_t maxLen) : _maxLen(maxLen) {}

  // 1行そろったら true を返し、line に入れる。空行は無視する。
  bool push(char c, std::string& line) {
    if (c == '\n') {
      const bool ok = !_overflow && !_buf.empty();
      if (ok) line.swap(_buf);
      if (_overflow) ++_dropped;
      _buf.clear();
      _overflow = false;
      return ok;
    }
    if (c == '\r' || _overflow) return false;
    if (_buf.size() >= _maxLen) {
      _overflow = true;
      _buf.clear();
      return false;
    }
    _buf.push_back(c);
    return false;
  }

  void reset() {
    _buf.clear();
    _overflow = false;
  }
  unsigned dropped() const { return _dropped; }

 private:
  std::string _buf;
  size_t _maxLen;
  bool _overflow = false;
  unsigned _dropped = 0;
};
