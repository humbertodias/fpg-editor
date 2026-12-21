#pragma once
#include <QtCore>
#include <cmath>

namespace Bennu {
// Side-effect-free expression grammar over the most recent runtime snapshot.
class DebugExpression {
  const QHash<QString, QString> &values;
  QString input;
  int at = 0;
  bool valid = true;
  void space() {
    while (at < input.size() && input[at].isSpace())
      ++at;
  }
  bool take(QString token) {
    space();
    if (!QStringView(input).mid(at).startsWith(token))
      return false;
    at += token.size();
    return true;
  }
  double number(QVariant value) {
    bool ok = false;
    auto n = value.toDouble(&ok);
    valid &= ok && qIsFinite(n);
    return n;
  }
  QVariant atom(int depth) {
    if (!valid || depth > 48) {
      valid = false;
      return {};
    }
    if (take("(")) {
      auto result = parse(1, depth + 1);
      valid &= take(")");
      return result;
    }
    if (take("-"))
      return -number(atom(depth + 1));
    if (take("!"))
      return double(!number(atom(depth + 1)));
    if (take("\"")) {
      auto end = input.indexOf('"', at);
      if (end < 0) {
        valid = false;
        return {};
      }
      auto result = input.mid(at, end - at);
      at = end + 1;
      return result;
    }
    static const QRegularExpression token(
        R"((?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?|[a-zA-Z_]\w*)");
    auto next = [&]() {
      space();
      auto m = token.match(input, at, QRegularExpression::NormalMatch,
                           QRegularExpression::AnchorAtOffsetMatchOption);
      if (!m.hasMatch()) {
        valid = false;
        return QString();
      }
      at = m.capturedEnd();
      return m.captured().toUpper();
    };
    auto name = next();
    if (!valid)
      return {};
    if (name.front().isDigit() || name.front() == '.')
      return number(name);
    while (valid) {
      if (take("."))
        name += "." + next();
      else if (take("[")) {
        double i = number(parse(1, depth + 1));
        valid &= take("]") && i >= 0 && i <= INT_MAX && floor(i) == i;
        if (valid)
          name += "[" + QString::number(int(i)) + "]";
      } else
        break;
    }
    auto value = values.value(name);
    if (value.startsWith('"'))
      return value.mid(1, value.size() - 2);
    return number(value);
  }
  QVariant parse(int min, int depth) {
    auto left = atom(depth);
    static const QList<QPair<QString, int>> ops = {
        {"||", 1}, {"&&", 2}, {"==", 3}, {"!=", 3}, {"<=", 4},
        {">=", 4}, {"<", 4},  {">", 4},  {"+", 5},  {"-", 5},
        {"*", 6},  {"/", 6},  {"%", 6}};
    while (valid) {
      space();
      auto it = std::find_if(ops.begin(), ops.end(), [&](const auto &op) {
        return QStringView(input).mid(at).startsWith(op.first);
      });
      if (it == ops.end() || it->second < min)
        break;
      auto op = it->first;
      at += op.size();
      auto right = parse(it->second + 1, depth + 1);
      if (op == "==" || op == "!=") {
        left = double((left == right) == (op == "=="));
        continue;
      }
      auto a = number(left), b = number(right);
      if (op == "+")
        left = a + b;
      if (op == "-")
        left = a - b;
      if (op == "*")
        left = a * b;
      if (op == "/" || op == "%") {
        if (!b) {
          valid = false;
          break;
        }
        left = op == "/" ? a / b : std::fmod(a, b);
      }
      if (op == "<")
        left = double(a < b);
      if (op == ">")
        left = double(a > b);
      if (op == "<=")
        left = double(a <= b);
      if (op == ">=")
        left = double(a >= b);
      if (op == "&&")
        left = double(a && b);
      if (op == "||")
        left = double(a || b);
    }
    return left;
  }

public:
  DebugExpression(const QHash<QString, QString> &vars, QString text)
      : values(vars), input(text) {}
  QVariant evaluate() {
    if (input.size() > 512)
      return {};
    auto result = parse(1, 0);
    space();
    if (!valid || at != input.size() ||
        (result.typeId() == QMetaType::Double && !qIsFinite(result.toDouble())))
      return {};
    return result;
  }
};
} // namespace Bennu
