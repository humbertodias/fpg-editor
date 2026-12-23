#pragma once
#include "fpg.h"
#include <deque>
#include <memory>

// One checkpoint per committed operation, including a multi-file import.
class History {
public:
  struct Move {
    bool abandoned = false;
  };
  using Link = std::shared_ptr<Move>;

private:
  uint64_t current = 0, serial = 0;
  struct State {
    Bytes data;
    int row;
    uint64_t revision;
    Link link;
  };
  std::deque<State> past, future;
  size_t bytes = 0;

public:
  void clear() {
    past.clear();
    future.clear();
    bytes = 0;
    current = serial = 0;
  }
  uint64_t revision() const { return current; }
  const Move *link(bool redo) const {
    const auto &stack = redo ? future : past;
    return stack.empty() ? nullptr : stack.back().link.get();
  }
  bool contains(const Move *id, bool redo) const {
    for (const auto &entry : redo ? future : past)
      if (entry.link.get() == id)
        return true;
    return false;
  }
  bool canUndo() const { return !past.empty(); }
  bool canRedo() const {
    return !future.empty() && !(link(true) && link(true)->abandoned);
  }
  void record(Bytes before, int row, const Archive &doc, Link link = {}) {
    if (before == doc.data())
      return;
    for (auto &s : future) {
      bytes -= s.data.size();
      if (s.link)
        s.link->abandoned = true;
    }
    future.clear();
    bytes += before.size();
    past.push_back({std::move(before), row, current, std::move(link)});
    current = ++serial;
    while (past.size() > 50 || (bytes > 96 * 1024 * 1024 && past.size() > 1)) {
      bytes -= past.front().data.size();
      past.pop_front();
    }
  }
  int restore(Archive &doc, int row, bool redo) {
    auto &from = redo ? future : past;
    auto &to = redo ? past : future;
    if (from.empty() || (redo && !canRedo()))
      return row;
    auto s = std::move(from.back());
    from.pop_back();
    bytes -= s.data.size();
    bytes += doc.data().size();
    to.push_back({doc.data(), row, current, std::move(s.link)});
    current = s.revision;
    doc.open(std::move(s.data));
    return s.row;
  }
};
