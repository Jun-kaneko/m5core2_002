#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

// ClaudeデスクトップアプリとつながるBLE(Nordic UART Service)。
namespace ble {

void begin(const char* name);
bool connected();
bool secure();
uint32_t passkey();     // ペアリング中だけ0以外
int read();             // 受信した1バイト。なければ -1
void send(const std::string& line);  // 末尾に改行を付けて送る
void forgetAll();       // 保存したペアリング情報を消して切断する
unsigned overflowBytes();

}  // namespace ble
