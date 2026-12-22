#include "SoftWrap.h"

#include <algorithm>
#include <utility>

namespace ClaudeChat
{
  namespace
  {
    // The soft breaks of old carried over to now, by one common prefix and one common suffix:
    // kept before the changed span, dropped inside it, shifted after it. An offset that no
    // longer holds '\n' in now is dropped. Keeps the order.
    std::vector<std::size_t> CarrySoftBreaks(std::string_view old, const std::vector<std::size_t>& soft, std::string_view now)
    {
      const std::size_t common = std::min(old.size(), now.size());
      std::size_t prefix = 0;
      while (prefix < common && old[prefix] == now[prefix]) {
        ++prefix;
      }
      // The suffix may not overlap the prefix in either text.
      std::size_t suffix = 0;
      while (suffix < common - prefix && old[old.size() - 1 - suffix] == now[now.size() - 1 - suffix]) {
        ++suffix;
      }
      const std::size_t oldSuffixStart = old.size() - suffix;
      const std::size_t nowSuffixStart = now.size() - suffix;

      std::vector<std::size_t> carried;
      carried.reserve(soft.size());
      for (const std::size_t offset : soft) {
        std::size_t moved;
        if (offset < prefix) {
          moved = offset;
        } else if (offset >= oldSuffixStart) {
          moved = offset - oldSuffixStart + nowSuffixStart;
        } else {
          continue; // inside the changed span
        }
        if (moved < now.size() && now[moved] == '\n') {
          carried.push_back(moved);
        }
      }
      return carried;
    }

    // Wraps the hard line text[begin, end) greedily, writing soft breaks into text and their
    // offsets, in order, into soft.
    void WrapLine(std::span<char> text, std::size_t begin, std::size_t end, float width, const SoftWrap::Measure& measure,
        std::vector<std::size_t>& soft)
    {
      std::size_t lineStart = begin;
      bool lineHasWord = false;
      std::size_t pos = begin;
      while (pos < end) {
        std::size_t wordStart = pos;
        while (wordStart < end && text[wordStart] == ' ') {
          ++wordStart;
        }
        if (wordStart == end) {
          return; // only trailing spaces left
        }
        std::size_t wordEnd = wordStart;
        while (wordEnd < end && text[wordEnd] != ' ') {
          ++wordEnd;
        }
        // The first word of a line always stays on it, however wide.
        if (lineHasWord) {
          const std::string_view candidate(text.data() + lineStart, wordEnd - lineStart);
          if (measure(candidate) > width) {
            // A word precedes this one on the line, so text[wordStart - 1] is a space.
            text[wordStart - 1] = '\n';
            soft.push_back(wordStart - 1);
            lineStart = wordStart;
          }
        }
        lineHasWord = true;
        pos = wordEnd;
      }
    }
  }

  bool SoftWrap::Reflow(std::span<char> text, float width, const Measure& measure)
  {
    const std::string_view now(text.data(), text.size());
    if (width == _width && now == _last) {
      return false;
    }

    const std::string before(now);
    const std::hash<std::string_view> hasher;
    const std::size_t beforeHash = hasher(before);
    // A text seen before (an undo putting it back) keeps the soft breaks it had then.
    const std::vector<std::size_t>* known = Recall(before, beforeHash);
    std::vector<std::size_t> soft = known ? *known : CarrySoftBreaks(_last, _soft, before);
    Remember(before, beforeHash, soft);

    // Back to the text as typed, then wrap each hard line.
    for (const std::size_t offset : soft) {
      text[offset] = ' ';
    }
    soft.clear();
    std::size_t lineBegin = 0;
    while (lineBegin <= text.size()) {
      std::size_t lineEnd = lineBegin;
      while (lineEnd < text.size() && text[lineEnd] != '\n') {
        ++lineEnd;
      }
      WrapLine(text, lineBegin, lineEnd, width, measure, soft);
      lineBegin = lineEnd + 1;
    }

    _last.assign(text.data(), text.size());
    _soft = std::move(soft);
    _width = width;
    Remember(_last, hasher(_last), _soft);
    return _last != before;
  }

  const std::vector<std::size_t>* SoftWrap::Recall(std::string_view text, std::size_t hash) const
  {
    for (auto it = _history.rbegin(); it != _history.rend(); ++it) {
      if (it->hash == hash && it->text.size() == text.size() && it->text == text) {
        return &it->soft;
      }
    }
    return nullptr;
  }

  void SoftWrap::Remember(std::string_view text, std::size_t hash, const std::vector<std::size_t>& soft)
  {
    std::erase_if(_history, [&](const Known& known) { return known.hash == hash && known.text == text; });
    _history.push_back(Known{ std::string(text), hash, soft });
    if (_history.size() > kHistory) {
      _history.erase(_history.begin());
    }
  }

  std::string SoftWrap::Unwrap(std::string_view text) const
  {
    std::string typed(text);
    for (const std::size_t offset : _soft) {
      if (offset < typed.size() && typed[offset] == '\n') {
        typed[offset] = ' ';
      }
    }
    return typed;
  }

  void SoftWrap::Clear() noexcept
  {
    _last.clear();
    _soft.clear();
    _width = std::numeric_limits<float>::quiet_NaN();
    _history.clear();
  }
}
