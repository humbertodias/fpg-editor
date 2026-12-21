#pragma once
#include <QtCore>

namespace Bennu {
// Reverse deltas point to a newer checkpoint. FIFO eviction therefore never
// removes a base while its dependents are still visible.
struct DebugDelta {
  static constexpr int groupSize = 8;
  static constexpr const char *fields[] = {"bundle", "image", "readings"};

  static qsizetype size(const QJsonObject &vm) {
    qsizetype total = vm.contains("baseSeq") ? 32 : 0;
    for (auto key : fields) {
      const auto value = vm[key];
      total += value.isArray() ? value.toArray().at(2).toString().size() + 32
                               : value.toString().size();
    }
    return total;
  }

  static QJsonObject encode(QJsonObject older, const QJsonObject &base,
                            qint64 baseSeq) {
    if (base.isEmpty() || older.isEmpty() ||
        older["program"] != base["program"])
      return older;
    for (auto key : fields) {
      const auto a = older.value(key).toString(), b = base[key].toString();
      const int n = qMin(a.size(), b.size());
      if (n < 96)
        continue;
      int left = 0, right = 0;
      while (left < n && a.at(left) == b.at(left))
        ++left;
      while (right < n - left &&
             a.at(a.size() - 1 - right) == b.at(b.size() - 1 - right))
        ++right;
      if (left + right < 96)
        continue;
      older[key] =
          QJsonArray{left, right, a.mid(left, a.size() - left - right)};
      older["baseSeq"] = baseSeq;
    }
    return older;
  }

  static QJsonObject apply(QJsonObject vm, const QJsonObject &base) {
    if (vm.value("program") != base.value("program"))
      return {};
    bool changed = false;
    for (auto key : fields) {
      if (!vm.value(key).isArray())
        continue;
      const auto patch = vm.value(key).toArray();
      if (patch.size() != 3 || !patch.at(2).isString() || !base[key].isString())
        return {};
      const int left = patch.at(0).toInt(-1), right = patch.at(1).toInt(-1);
      const auto b = base[key].toString(), mid = patch.at(2).toString();
      if (left < 0 || right < 0 || left > b.size() || right > b.size() - left ||
          left + mid.size() + right > 16 * 1024 * 1024)
        return {};
      vm[key] = b.left(left) + mid + b.right(right);
      changed = true;
    }
    vm.remove("baseSeq");
    return changed ? vm : QJsonObject{};
  }

  static QJsonObject at(const QList<QJsonObject> &events, qsizetype index,
                        int depth = 0) {
    if (index < 0 || index >= events.size() || depth >= groupSize)
      return {};
    const auto &event = events.at(index);
    const auto vm = event["vm"].toObject();
    if (!vm.contains("baseSeq"))
      return vm;
    const qint64 ref = vm["baseSeq"].toInteger(-1);
    const qint64 seq = event["seq"].toInteger(-1);
    if (seq < 1 || ref <= seq || ref - seq >= events.size() - index)
      return {};
    auto next = index + (ref - seq);
    if (events.at(next)["seq"].toInteger() != ref)
      return {};
    return apply(vm, at(events, next, depth + 1));
  }
};
} // namespace Bennu
