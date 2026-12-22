#pragma once

#include <cstddef>
#include <functional>
#include <limits>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ClaudeChat
{
  // Word wrap for the prompt box. ImGui 1.90.8's multi-line input box cannot wrap, so the window
  // re-flows the draft itself: at the last space before the box's width it puts a "soft" line
  // break in place of the space. A space and a line break are both one byte (and neither byte
  // occurs inside a multi-byte UTF-8 sequence), so the length, the cursor and the selection stay
  // valid. Line breaks the user typed (Shift+Enter, Ctrl+Enter) or pasted are "hard" and stay.
  //
  // The soft breaks are remembered by offset. After an edit, Reflow compares the new text with
  // the text it left last time (one common prefix and one common suffix): soft breaks inside the
  // changed span are dropped, those after it shift by the length change, and any '\n' the edit
  // brought in is hard.
  //
  // An undo can put back an older text whole, soft breaks and all, which that comparison cannot
  // see. So Reflow also keeps the last few texts it saw (each input, with the soft breaks carried
  // into it, and each output) with their soft breaks; a text that exactly equals one of them takes
  // its soft breaks from there. Any other text not derived by one edit (a replaced buffer) goes
  // through the comparison: its own '\n' that no longer line up are hard.
  class SoftWrap
  {
  public:
    // Width of a run of text in the box's font, in the same unit as Reflow's width.
    using Measure = std::function<float(std::string_view)>;

    // Re-flows text in place. Only swaps ' ' and soft '\n', so the length, the cursor and the
    // selection stay valid. Returns true if any byte changed. With the same text and width as
    // the previous call it returns false without measuring anything.
    //
    // Each hard line wraps greedily: a line runs from its start to the end of the next word
    // (trailing space not counted) while that measures at most width; the space before the
    // first word that does not fit becomes a soft break. A word wider than width is not
    // broken; the next break comes at the first space after it.
    bool Reflow(std::span<char> text, float width, const Measure& measure);

    // The text with its soft breaks turned back into spaces: what the user typed. Expects the
    // text as left by the last Reflow. On any other text it only replaces the recorded offsets
    // that still hold '\n', and leaves everything else alone.
    std::string Unwrap(std::string_view text) const;

    // After a send: no draft, no soft breaks, no remembered texts.
    void Clear() noexcept;

  private:
    // A text Reflow has seen and its soft breaks, for an undo that puts it back.
    struct Known
    {
      std::string text;
      std::size_t hash = 0;
      std::vector<std::size_t> soft;
    };
    static constexpr std::size_t kHistory = 32;

    const std::vector<std::size_t>* Recall(std::string_view text, std::size_t hash) const;
    void Remember(std::string_view text, std::size_t hash, const std::vector<std::size_t>& soft);

    std::string _last;                                      // the text as left by the previous Reflow
    std::vector<std::size_t> _soft;                         // sorted offsets of soft breaks in _last
    float _width = std::numeric_limits<float>::quiet_NaN(); // the width of the previous Reflow
    std::vector<Known> _history;                            // oldest first, at most kHistory, texts unique
  };
}
