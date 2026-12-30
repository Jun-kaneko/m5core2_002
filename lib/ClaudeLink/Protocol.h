#pragma once
#include <ArduinoJson.h>
#include <cstdint>
#include <string>

// Claudeデスクトップアプリから届くJSONの解釈。
// 仕様: https://github.com/anthropics/claude-desktop-buddy/blob/main/REFERENCE.md
namespace claude {

enum class MsgType { Invalid, Snapshot, Turn, Time, Command, Unknown };

struct Message {
  MsgType type = MsgType::Invalid;
  // Snapshot
  int total = 0;
  int running = 0;
  int waiting = 0;
  bool hasPrompt = false;
  std::string tool;
  // Time
  int64_t epoch = 0;
  int32_t tzOffset = 0;
  // Command
  std::string cmd;
};

inline Message parse(const std::string& line) {
  Message m;
  JsonDocument doc;
  if (deserializeJson(doc, line) || !doc.is<JsonObject>()) return m;

  if (doc["cmd"].is<const char*>()) {
    m.type = MsgType::Command;
    m.cmd = doc["cmd"].as<const char*>();
  } else if (doc["evt"].is<const char*>()) {
    m.type = std::string(doc["evt"].as<const char*>()) == "turn" ? MsgType::Turn : MsgType::Unknown;
  } else if (doc["time"].is<JsonArray>()) {
    m.type = MsgType::Time;
    m.epoch = doc["time"][0] | (int64_t)0;
    m.tzOffset = doc["time"][1] | (int32_t)0;
  } else if (doc["total"].is<int>()) {
    m.type = MsgType::Snapshot;
    m.total = doc["total"] | 0;
    m.running = doc["running"] | 0;
    m.waiting = doc["waiting"] | 0;
    m.hasPrompt = doc["prompt"].is<JsonObject>();
    m.tool = doc["prompt"]["tool"] | "";
  } else {
    m.type = MsgType::Unknown;
  }
  return m;
}

}  // namespace claude
