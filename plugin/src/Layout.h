#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <string_view>
#include <vector>

#include "Markdown.h"

namespace ClaudeChat
{
  // A piece of spans[span] on one line. x is the offset from the line start.
  struct Run
  {
    std::size_t span = 0;
    std::string text;
    float x = 0.0f;
    float width = 0.0f;
  };

  struct Line
  {
    std::vector<Run> runs;
  };

  // Width of text drawn in spans[span]'s face. Must be >= 0.
  using SpanMeasure = std::function<float(const Md::Span& span, std::string_view text)>;

  // Greedy word-wrap of styled spans to width. Breaks at spaces (the space at a break is
  // dropped), at '\n', and inside a word wider than width (by character, on UTF-8
  // boundaries, at least one character per line). Terminates for any width. Adjacent pieces of
  // one span on a line are one Run; runs on a line are contiguous.
  std::vector<Line> WrapSpans(const std::vector<Md::Span>& spans, float width, const SpanMeasure& measure);
}
