#include "Screen.h"

#include <M5Unified.h>

namespace screen {
namespace {

M5Canvas canvas(&M5.Display);

constexpr uint32_t kBlack = 0x000000;
constexpr uint32_t kWhite = 0xFFFFFF;
constexpr uint32_t kGray = 0xAAAAAA;

struct Theme {
  uint32_t bg, fg, sub;
};

Theme themeOf(const View& v) {
  if (v.passkey || v.recordOnly) return {kBlack, kWhite, kGray};
  switch (v.state) {
    case State::Waiting: return {0xFF9200, kBlack, kBlack};
    case State::Working: return {0x002455, kWhite, 0xB6DBFF};
    case State::Done: return {0x006D00, kWhite, 0xDBFFDB};
    default: return {kBlack, kWhite, kGray};
  }
}

void text(const char* s, int x, int y, const lgfx::IFont* font, uint32_t color,
          textdatum_t datum = middle_center, float size = 1) {
  canvas.setFont(font);
  canvas.setTextSize(size);
  canvas.setTextDatum(datum);
  canvas.setTextColor(color);
  canvas.drawString(s, x, y);
}

void duration(char* out, size_t n, uint32_t ms) {
  const uint32_t s = ms / 1000;
  if (s < 60) snprintf(out, n, "%lu秒", (unsigned long)s);
  else if (s < 3600) snprintf(out, n, "%lu分%02lu秒", (unsigned long)(s / 60), (unsigned long)(s % 60));
  else snprintf(out, n, "%lu時間%02lu分", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60));
}

void topBar(const View& v, const Theme& t) {
  char buf[32];
  if (v.clockSec >= 0 && v.state != State::Idle) {
    snprintf(buf, sizeof(buf), "%ld:%02ld", (long)(v.clockSec / 3600), (long)(v.clockSec / 60 % 60));
    text(buf, 8, 14, &fonts::lgfxJapanGothic_20, t.sub, middle_left);
  }
  text(v.note, 160, 14, &fonts::lgfxJapanGothic_16, t.sub);
  if (v.battery >= 0) {
    snprintf(buf, sizeof(buf), "%s %d%%", v.usb ? "USB" : "電池", v.battery);
    text(buf, 312, 14, &fonts::lgfxJapanGothic_20, t.sub, middle_right);
  }
}

// 今日の待ちを、見出し付きの表の1行として出す。長さのわからない待ちの回数は、CSVで確認する。
void summaryRow(const char* label, const char* total, const char* count, const char* longest, int y,
                uint32_t color) {
  const lgfx::IFont* font = &fonts::lgfxJapanGothic_16;
  text(label, 10, y, font, color, middle_left);
  text(total, 174, y, font, color, middle_right);
  text(count, 226, y, font, color, middle_right);
  text(longest, 312, y, font, color, middle_right);
}

void summaryLine(const char* label, const waitlog::DaySummary& s, int y, uint32_t color) {
  char total[24], count[16], longest[24];
  duration(total, sizeof(total), s.totalMs);
  snprintf(count, sizeof(count), "%lu回", (unsigned long)s.count);
  duration(longest, sizeof(longest), s.longestMs);
  summaryRow(label, total, count, longest, y, color);
}

void todayBar(const View& v, const Theme& t) {
  canvas.drawFastHLine(8, 180, 304, t.sub);
  if (v.storageError) {
    text("記録を保存できません", 160, 212, &fonts::lgfxJapanGothic_24, t.fg);
    return;
  }
  summaryRow("今日", "合計", "回数", "最長", 191, t.sub);
  summaryLine("確認待ち", v.today, 210, t.fg);
  summaryLine("指示待ち", v.todayIdle, 229, t.fg);
}

void drawPasskey(const View& v) {
  char buf[8];
  snprintf(buf, sizeof(buf), "%06lu", (unsigned long)v.passkey);
  text("PCにこの番号を入力", 160, 60, &fonts::lgfxJapanGothic_28, kWhite);
  text(buf, 160, 135, &fonts::Font7, 0xFFDB00);
}

void drawRecordOnly(const View& v) {
  text("記録モード", 160, 70, &fonts::lgfxJapanGothic_36, kWhite);
  text(v.state == State::Disconnected ? "接続待ち" : "接続中", 160, 118, &fonts::lgfxJapanGothic_24, kGray);
  text("中央下を2秒押すと戻ります", 160, 200, &fonts::lgfxJapanGothic_20, kGray);
}

void drawState(const View& v, const Theme& t) {
  char buf[48];
  switch (v.state) {
    case State::Disconnected:
      text(v.linked ? "データ待ち" : "接続待ち", 160, 80, &fonts::lgfxJapanGothic_40, t.fg);
      text(v.linked ? "PCとつながりました" : "名前: Claude-Core2", 160, 130, &fonts::lgfxJapanGothic_20, t.sub);
      break;
    case State::Idle:
      if (v.clockSec >= 0) {
        snprintf(buf, sizeof(buf), "%ld:%02ld", (long)(v.clockSec / 3600), (long)(v.clockSec / 60 % 60));
        text(buf, 160, 84, &fonts::Font7, t.fg, middle_center, 1.5f);
      }
      if (v.idleActive) {
        char d[24];
        duration(d, sizeof(d), v.idleMs);
        snprintf(buf, sizeof(buf), "指示待ち %s", d);
      } else {
        snprintf(buf, sizeof(buf), "待機");
      }
      text(buf, 160, 152, &fonts::lgfxJapanGothic_28, t.sub);
      break;
    case State::Working:
      text("作業中", 160, 84, &fonts::lgfxJapanGothic_40, t.fg, middle_center, 1.5f);
      snprintf(buf, sizeof(buf), "動いている %d / 全部で %d", v.running, v.total);
      text(buf, 160, 150, &fonts::lgfxJapanGothic_20, t.sub);
      break;
    case State::Waiting: {
      text("確認待ち", 160, 50, &fonts::lgfxJapanGothic_40, t.fg);
      const uint32_t s = v.currentMs / 1000;
      if (s < 3600) snprintf(buf, sizeof(buf), "%lu:%02lu", (unsigned long)(s / 60), (unsigned long)(s % 60));
      else snprintf(buf, sizeof(buf), "%lu:%02lu:%02lu", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
      text(buf, 160, 114, &fonts::Font7, t.fg, middle_center, 1.5f);
      if (v.partial) text("これより長く待っています", 160, 168, &fonts::lgfxJapanGothic_16, t.fg);
      else if (v.waiting > 1) {
        snprintf(buf, sizeof(buf), "%d件が待っています", v.waiting);
        text(buf, 160, 168, &fonts::lgfxJapanGothic_16, t.fg);
      }
      break;
    }
    case State::Done:
      text("終わりました", 160, 70, &fonts::lgfxJapanGothic_40, t.fg, middle_center, 1.2f);
      if (v.idleActive) {
        char d[24];
        duration(d, sizeof(d), v.idleMs);
        snprintf(buf, sizeof(buf), "指示待ち %s", d);
        text(buf, 160, 122, &fonts::lgfxJapanGothic_28, t.fg);
      }
      text("触れると消えます", 160, 160, &fonts::lgfxJapanGothic_20, t.sub);
      break;
  }
}

}  // namespace

bool begin() {
  canvas.setColorDepth(8);
  return canvas.createSprite(M5.Display.width(), M5.Display.height()) != nullptr;
}

void draw(const View& v) {
  const Theme t = themeOf(v);
  canvas.fillSprite(t.bg);
  if (v.passkey) {
    drawPasskey(v);
  } else if (v.recordOnly) {
    drawRecordOnly(v);
  } else {
    topBar(v, t);
    drawState(v, t);
    todayBar(v, t);
  }
  if (v.toast) {
    canvas.fillRoundRect(50, 85, 220, 70, 10, kWhite);
    canvas.drawRoundRect(50, 85, 220, 70, 10, kBlack);
    text(v.toast, 160, 120, &fonts::lgfxJapanGothic_36, kBlack);
  }
  canvas.pushSprite(0, 0);
}

void dump() {
  // 8ビット色(RGB332)のまま、「続いた数, 色」の組を16進数で出す。PC側で画像に直す。
  const auto* p = (const uint8_t*)canvas.getBuffer();
  const size_t len = canvas.bufferLength();
  Serial.printf("IMG:begin %d %d\n", (int)canvas.width(), (int)canvas.height());
  char line[129];
  size_t n = 0;
  for (size_t i = 0; p && i < len;) {
    size_t run = 1;
    while (i + run < len && run < 255 && p[i + run] == p[i]) ++run;
    n += snprintf(line + n, sizeof(line) - n, "%02x%02x", (unsigned)run, p[i]);
    i += run;
    if (n >= 128 || i >= len) {
      Serial.printf("IMG:%s\n", line);
      n = 0;
    }
  }
  Serial.println("IMG:end");
}

}  // namespace screen
