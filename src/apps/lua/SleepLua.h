#pragma once

#include <cstddef>
#include <string_view>

class InkadeArena;

namespace SleepLua {
constexpr size_t maxSource = 8192;
constexpr size_t maxText = 192;
constexpr size_t maxCommands = 24;

struct Snapshot {
  int width, height, battery;
  const char* time;
  const char* date;
  const char* message;
  const char* title;
  const char* author;
  int progress;
  bool reading;
};

enum class Op { Clear, Text, Progress, Image };
struct Command {
  Op op;
  int y;
  int value;
  char text[maxText + 1];
};
struct Plan {
  Command commands[maxCommands];
  size_t size;
};

struct Feed {
  char name[33];
  char value[maxText + 1];
  bool available;
};
struct Dashboard {
  static constexpr size_t maxFeeds = 4;
  Feed feeds[maxFeeds];
  size_t count;
  void* context;
  void (*fetch)(Dashboard&);
};

bool validName(std::string_view name);
// The caller owns the arena, including the returned plan, through the last draw.
const Plan* compile(InkadeArena& arena, std::string_view source, const Snapshot& data, Dashboard* dashboard = nullptr);
}  // namespace SleepLua
