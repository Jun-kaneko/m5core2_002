#include <unity.h>

#include "DeviceState.h"
#include "IdleTracker.h"
#include "LineBuffer.h"
#include "Notifier.h"
#include "Protocol.h"
#include "WaitLog.h"
#include "WaitTracker.h"

using claude::MsgType;
using claude::parse;

void setUp() {}
void tearDown() {}

static int feed(LineBuffer& b, const std::string& s, std::string& last) {
  int n = 0;
  for (char c : s) n += b.push(c, last) ? 1 : 0;
  return n;
}

void test_line_split_across_packets() {
  LineBuffer b(64);
  std::string l;
  TEST_ASSERT_EQUAL(0, feed(b, "{\"tot", l));
  TEST_ASSERT_EQUAL(1, feed(b, "al\":1}\n", l));
  TEST_ASSERT_EQUAL_STRING("{\"total\":1}", l.c_str());
}

void test_multiple_and_empty_lines() {
  LineBuffer b(64);
  std::string l;
  TEST_ASSERT_EQUAL(2, feed(b, "a\n\r\n\nb\r\n", l));
  TEST_ASSERT_EQUAL_STRING("b", l.c_str());
}

void test_too_long_line_is_dropped_whole() {
  LineBuffer b(4);
  std::string l;
  TEST_ASSERT_EQUAL(0, feed(b, "123456789\n", l));
  TEST_ASSERT_EQUAL(1, b.dropped());
  TEST_ASSERT_EQUAL(1, feed(b, "1234\n", l));
  TEST_ASSERT_EQUAL_STRING("1234", l.c_str());
}

void test_snapshot_with_prompt() {
  auto m = parse(R"({"total":3,"running":1,"waiting":1,"msg":"approve: Bash","entries":["10:42 git push"],"tokens":184502,"tokens_today":31200,"prompt":{"id":"req_abc123","tool":"Bash","hint":"rm -rf /tmp/foo"}})");
  TEST_ASSERT_TRUE(m.type == MsgType::Snapshot);
  TEST_ASSERT_EQUAL(3, m.total);
  TEST_ASSERT_EQUAL(1, m.running);
  TEST_ASSERT_EQUAL(1, m.waiting);
  TEST_ASSERT_TRUE(m.hasPrompt);
  TEST_ASSERT_EQUAL_STRING("Bash", m.tool.c_str());
}

void test_snapshot_without_prompt() {
  auto m = parse(R"({"total":0,"running":0,"waiting":0})");
  TEST_ASSERT_TRUE(m.type == MsgType::Snapshot);
  TEST_ASSERT_FALSE(m.hasPrompt);
  TEST_ASSERT_EQUAL_STRING("", m.tool.c_str());
}

void test_other_messages() {
  TEST_ASSERT_TRUE(parse(R"({"evt":"turn","role":"assistant","content":[]})").type == MsgType::Turn);
  auto t = parse(R"({"time":[1775731234,-25200]})");
  TEST_ASSERT_TRUE(t.type == MsgType::Time);
  TEST_ASSERT_TRUE(t.epoch == 1775731234);
  TEST_ASSERT_EQUAL(-25200, t.tzOffset);
  auto c = parse(R"({"cmd":"status"})");
  TEST_ASSERT_TRUE(c.type == MsgType::Command);
  TEST_ASSERT_EQUAL_STRING("status", c.cmd.c_str());
}

void test_broken_json() {
  TEST_ASSERT_TRUE(parse("{\"total\":").type == MsgType::Invalid);
  TEST_ASSERT_TRUE(parse("[1,2]").type == MsgType::Invalid);
  TEST_ASSERT_TRUE(parse("{\"x\":1}").type == MsgType::Unknown);
}

void test_wait_counts_overlap_once() {
  WaitTracker w;
  TEST_ASSERT_FALSE(w.update(0, 1000));
  TEST_ASSERT_FALSE(w.update(1, 2000));
  TEST_ASSERT_FALSE(w.update(2, 3000));
  TEST_ASSERT_FALSE(w.update(1, 4000));
  TEST_ASSERT_EQUAL(2500, w.currentMs(4500));
  TEST_ASSERT_TRUE(w.update(0, 5000));
  TEST_ASSERT_EQUAL(3000, w.lastMs());
  TEST_ASSERT_EQUAL(1, w.count());
}

void test_wait_disconnect_is_unknown() {
  WaitTracker w;
  w.update(0, 0);
  w.update(1, 10);
  w.disconnected();
  TEST_ASSERT_FALSE(w.active());
  TEST_ASSERT_FALSE(w.update(0, 9000));
  TEST_ASSERT_EQUAL(0, w.count());
  TEST_ASSERT_EQUAL(1, w.unknownCount());
}

void test_wait_resumed_after_disconnect_counts_unknown_once() {
  WaitTracker w;
  w.update(0, 0);
  w.update(1, 10);
  w.disconnected();
  w.update(1, 5000);
  TEST_ASSERT_TRUE(w.partial());
  TEST_ASSERT_FALSE(w.update(0, 9000));
  TEST_ASSERT_EQUAL(0, w.count());
  TEST_ASSERT_EQUAL(1, w.unknownCount());
  w.update(1, 10000);
  TEST_ASSERT_FALSE(w.partial());
  TEST_ASSERT_TRUE(w.update(0, 11000));
  TEST_ASSERT_EQUAL(1000, w.lastMs());
}

void test_wait_already_running_at_connect_is_unknown() {
  WaitTracker w;
  w.update(1, 1000);
  TEST_ASSERT_TRUE(w.partial());
  TEST_ASSERT_EQUAL(1, w.unknownCount());
  TEST_ASSERT_FALSE(w.update(0, 2000));
  TEST_ASSERT_EQUAL(0, w.count());
}

void test_wait_survives_millis_wrap() {
  WaitTracker w;
  w.update(0, 0xFFFFFE00u);
  w.update(1, 0xFFFFFF00u);
  TEST_ASSERT_TRUE(w.update(0, 0x00000100u));
  TEST_ASSERT_EQUAL(0x200, w.lastMs());
}

void test_record_round_trip_and_corruption() {
  WaitRecord a, b;
  a.startEpoch = 0xF1234567u;
  a.durationMs = 55757;
  a.recordOnly = true;
  uint8_t buf[waitlog::kRecordSize];
  waitlog::encode(a, buf);
  TEST_ASSERT_TRUE(waitlog::decode(buf, b));
  TEST_ASSERT_TRUE(b.startEpoch == a.startEpoch);
  TEST_ASSERT_EQUAL(55757, b.durationMs);
  TEST_ASSERT_TRUE(b.recordOnly);
  TEST_ASSERT_FALSE(b.unknown);
  for (size_t i = 0; i < sizeof(buf); ++i) {
    buf[i] ^= 0x10;
    TEST_ASSERT_FALSE(waitlog::decode(buf, b));
    buf[i] ^= 0x10;
  }
}

void test_local_day_boundary() {
  const int32_t jst = 32400;
  // 2026-12-30 14:59:59 UTC = 23:59:59 JST、その1秒後に日付が変わる
  const int64_t t = 1798642799;
  TEST_ASSERT_EQUAL(waitlog::localDay(t, jst) + 1, waitlog::localDay(t + 1, jst));
  TEST_ASSERT_EQUAL(waitlog::localDay(t, 0), waitlog::localDay(t + 1, 0));
  TEST_ASSERT_EQUAL(-1, waitlog::localDay(0, -3600));
}

void test_day_summary() {
  waitlog::DaySummary d;
  WaitRecord r;
  r.startEpoch = 1798642799;
  r.durationMs = 500;
  d.day = waitlog::localDay(r.startEpoch, 32400);
  d.add(r, 32400);
  r.durationMs = 200;
  d.add(r, 32400);
  r.unknown = true;
  d.add(r, 32400);
  r.unknown = false;
  r.startEpoch += 1;  // 翌日
  d.add(r, 32400);
  TEST_ASSERT_EQUAL(700, d.totalMs);
  TEST_ASSERT_EQUAL(500, d.longestMs);
  TEST_ASSERT_EQUAL(2, d.count);
  TEST_ASSERT_EQUAL(1, d.unknown);
}

void test_state_flow() {
  DeviceState s;
  TEST_ASSERT_TRUE(s.update(false, 0, 0, 0) == State::Disconnected);
  TEST_ASSERT_TRUE(s.update(true, 0, 0, 1) == State::Idle);
  TEST_ASSERT_TRUE(s.update(true, 1, 0, 2) == State::Working);
  TEST_ASSERT_TRUE(s.update(true, 1, 1, 3) == State::Waiting);
  TEST_ASSERT_TRUE(s.update(true, 0, 0, 4) == State::Done);
  TEST_ASSERT_TRUE(s.update(true, 0, 0, 4 + DeviceState::kDoneMs - 1) == State::Done);
  TEST_ASSERT_TRUE(s.update(true, 0, 0, 4 + DeviceState::kDoneMs) == State::Idle);
}

void test_state_done_is_cleared() {
  DeviceState s;
  s.update(true, 1, 0, 0);
  s.update(true, 0, 0, 1);
  s.acknowledge();
  TEST_ASSERT_TRUE(s.update(true, 0, 0, 2) == State::Idle);
  s.update(true, 1, 0, 3);
  s.update(false, 0, 0, 4);  // 切断中に終わったかどうかはわからない
  TEST_ASSERT_TRUE(s.update(true, 0, 0, 5) == State::Idle);
}

using Event = Notifier::Event;

void test_notify_waits_then_repeats() {
  Notifier n;
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, false, 1000) == Event::None);
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, false, 3999) == Event::None);
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, false, 4000) == Event::WaitAlert);
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, false, 33999) == Event::None);
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, false, 34000) == Event::WaitAlert);
  TEST_ASSERT_TRUE(n.update(State::Working, 0, false, 35000) == Event::Stop);
  TEST_ASSERT_TRUE(n.update(State::Working, 0, false, 99000) == Event::None);
}

void test_notify_quick_answer_is_silent() {
  Notifier n;
  n.update(State::Waiting, 1, false, 0);
  TEST_ASSERT_TRUE(n.update(State::Working, 0, false, 2000) == Event::Stop);
  TEST_ASSERT_TRUE(n.update(State::Working, 0, false, 5000) == Event::None);
}

void test_notify_acknowledge_until_new_wait() {
  Notifier n;
  TEST_ASSERT_FALSE(n.acknowledge());
  n.update(State::Waiting, 1, false, 0);
  TEST_ASSERT_TRUE(n.acknowledge());
  TEST_ASSERT_FALSE(n.acknowledge());
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, false, 90000) == Event::None);
  n.update(State::Waiting, 2, false, 91000);  // 別のセッションも待ち始めた
  TEST_ASSERT_TRUE(n.update(State::Waiting, 2, false, 94000) == Event::WaitAlert);
  TEST_ASSERT_TRUE(n.acknowledge());
  n.update(State::Waiting, 1, false, 95000);  // 減っただけなら鳴らさない
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, false, 200000) == Event::None);
  n.update(State::Working, 0, false, 201000);
  n.update(State::Waiting, 1, false, 202000);
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, false, 205000) == Event::WaitAlert);
}

void test_notify_quiet() {
  Notifier n;
  n.update(State::Waiting, 1, true, 0);
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, true, 3000) == Event::None);
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, false, 10000) == Event::None);
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, false, 33000) == Event::WaitAlert);
  TEST_ASSERT_TRUE(n.update(State::Waiting, 1, true, 33100) == Event::Stop);
  n.update(State::Working, 0, true, 34000);
  TEST_ASSERT_TRUE(n.update(State::Done, 0, true, 35000) == Event::None);
  TEST_ASSERT_TRUE(n.update(State::Done, 0, false, 36000) == Event::None);
}

void test_notify_done_once() {
  Notifier n;
  n.update(State::Working, 0, false, 0);
  TEST_ASSERT_TRUE(n.update(State::Done, 0, false, 1) == Event::DoneChime);
  TEST_ASSERT_TRUE(n.update(State::Done, 0, false, 2) == Event::None);
  n.update(State::Waiting, 1, false, 3);
  TEST_ASSERT_TRUE(n.update(State::Done, 0, false, 4) == Event::DoneChime);
}

void test_flip_needs_steady_position() {
  FlipDetector f;
  TEST_ASSERT_FALSE(f.update(1.0f, 0));
  TEST_ASSERT_FALSE(f.update(-1.0f, 100));
  TEST_ASSERT_TRUE(f.ignoreTouch());
  TEST_ASSERT_FALSE(f.update(0.2f, 500));  // 途中で戻した
  TEST_ASSERT_FALSE(f.ignoreTouch());
  f.update(-1.0f, 600);
  TEST_ASSERT_FALSE(f.update(-1.0f, 1300));
  TEST_ASSERT_TRUE(f.update(-1.0f, 1400));
  TEST_ASSERT_TRUE(f.update(-0.5f, 1500));  // 少し傾いただけ
  f.update(1.0f, 1600);
  TEST_ASSERT_FALSE(f.update(1.0f, 2000));
}

void test_idle_starts_after_work() {
  IdleTracker t;
  TEST_ASSERT_FALSE(t.update(0, 0, 0));  // つないだ時点で止まっていた
  TEST_ASSERT_FALSE(t.active());
  t.update(1, 0, 1000);
  t.update(1, 1, 2000);  // 確認待ちは指示待ちに入れない
  TEST_ASSERT_FALSE(t.active());
  t.update(0, 0, 5000);
  TEST_ASSERT_TRUE(t.active());
  TEST_ASSERT_EQUAL(3000, t.currentMs(8000));
  TEST_ASSERT_TRUE(t.update(1, 0, 65000));
  TEST_ASSERT_EQUAL(60000, t.lastMs());
  TEST_ASSERT_EQUAL(0, t.unknownCount());
}

void test_idle_short_gap_is_ignored() {
  IdleTracker t;
  t.update(1, 0, 0);
  t.update(0, 0, 1000);
  TEST_ASSERT_FALSE(t.update(1, 0, 1000 + IdleTracker::kMinMs - 1));
  t.update(0, 0, 10000);
  TEST_ASSERT_TRUE(t.update(1, 0, 10000 + IdleTracker::kMinMs));
}

void test_idle_disconnect_is_unknown() {
  IdleTracker t;
  t.update(1, 0, 0);
  t.update(0, 0, 1000);
  t.disconnected();
  TEST_ASSERT_EQUAL(1, t.unknownCount());
  TEST_ASSERT_FALSE(t.update(0, 0, 5000));
  TEST_ASSERT_FALSE(t.active());
  TEST_ASSERT_FALSE(t.update(1, 0, 9000));
  TEST_ASSERT_EQUAL(1, t.unknownCount());
}

void test_record_kind_and_away() {
  WaitRecord a, b;
  uint8_t buf[waitlog::kRecordSize];
  a.instruction = true;
  a.durationMs = 1000;
  waitlog::encode(a, buf);
  TEST_ASSERT_TRUE(waitlog::decode(buf, b));
  TEST_ASSERT_TRUE(b.instruction);
  waitlog::DaySummary confirm, instruct;
  instruct.instruction = true;
  confirm.add(a, 0);
  instruct.add(a, 0);
  a.durationMs = waitlog::kAwayMs + 1;
  instruct.add(a, 0);
  TEST_ASSERT_EQUAL(0, confirm.count);
  TEST_ASSERT_EQUAL(1, instruct.count);
  TEST_ASSERT_EQUAL(1000, instruct.totalMs);
  TEST_ASSERT_EQUAL(1, instruct.away);
  a.instruction = false;  // 確認待ちは長くても合計に入れる
  confirm.add(a, 0);
  TEST_ASSERT_EQUAL(1, confirm.count);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_line_split_across_packets);
  RUN_TEST(test_multiple_and_empty_lines);
  RUN_TEST(test_too_long_line_is_dropped_whole);
  RUN_TEST(test_snapshot_with_prompt);
  RUN_TEST(test_snapshot_without_prompt);
  RUN_TEST(test_other_messages);
  RUN_TEST(test_broken_json);
  RUN_TEST(test_wait_counts_overlap_once);
  RUN_TEST(test_wait_disconnect_is_unknown);
  RUN_TEST(test_wait_resumed_after_disconnect_counts_unknown_once);
  RUN_TEST(test_wait_already_running_at_connect_is_unknown);
  RUN_TEST(test_wait_survives_millis_wrap);
  RUN_TEST(test_record_round_trip_and_corruption);
  RUN_TEST(test_local_day_boundary);
  RUN_TEST(test_day_summary);
  RUN_TEST(test_state_flow);
  RUN_TEST(test_state_done_is_cleared);
  RUN_TEST(test_notify_waits_then_repeats);
  RUN_TEST(test_notify_quick_answer_is_silent);
  RUN_TEST(test_notify_acknowledge_until_new_wait);
  RUN_TEST(test_notify_quiet);
  RUN_TEST(test_notify_done_once);
  RUN_TEST(test_flip_needs_steady_position);
  RUN_TEST(test_idle_starts_after_work);
  RUN_TEST(test_idle_short_gap_is_ignored);
  RUN_TEST(test_idle_disconnect_is_unknown);
  RUN_TEST(test_record_kind_and_away);
  return UNITY_END();
}
