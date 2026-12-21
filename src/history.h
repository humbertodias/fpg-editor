#pragma once
#include "fpg.h"
#include <deque>

// One checkpoint per committed operation, including a multi-file import.
class History {
  struct State {
    Bytes data;
    int row;
  };
  std::deque<State> past, future;
  size_t bytes = 0;

public:
  void clear() {
    past.clear();
    future.clear();
    bytes = 0;
  }
  bool canUndo() const { return !past.empty(); }
  bool canRedo() const { return !future.empty(); }
  void record(Bytes before, int row, const Archive &doc) {
    if (before == doc.data())
      return;
    for (auto &s : future)
      bytes -= s.data.size();
    future.clear();
    bytes += before.size();
    past.push_back({std::move(before), row});
    while (past.size() > 50 || (bytes > 96 * 1024 * 1024 && past.size() > 1)) {
      bytes -= past.front().data.size();
      past.pop_front();
    }
  }
  int restore(Archive &doc, int row, bool redo) {
    auto &from = redo ? future : past;
    auto &to = redo ? past : future;
    if (from.empty())
      return row;
    auto s = std::move(from.back());
    from.pop_back();
    bytes -= s.data.size();
    bytes += doc.data().size();
    to.push_back({doc.data(), row});
    doc.open(std::move(s.data));
    return s.row;
  }
};
