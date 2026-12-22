#pragma once

// Draws one reply's parsed Markdown in the Claude Code panel's style (spec section 2), with the
// palette and faces from Look.h. DLL only: it needs the framework's ImGui.

#include <memory>
#include <string_view>
#include <unordered_map>

#include "Markdown.h"

namespace ClaudeChat
{
  // Per-block lines from WrapSpans, sizes and the total height; valid for one width.
  struct DocLayout;

  // Render thread only. Call inside our window, with the body face current (the layout is
  // measured in the faces it pushes, relative to it).
  class MarkdownView
  {
  public:
    // Draws doc at the cursor within width, as one item of CachedHeight(replyId, width): the
    // cursor ends below it, as after a Dummy of that height. Builds the layout (measuring in the
    // faces, inside try/catch) when none is cached for this reply, or the width (floored to a
    // whole pixel) or the current font size (the body face's) changed; on other frames it only
    // reads the cached one. Draws inside an ID scope keyed by replyId, so its tables' IDs never
    // collide with another reply's. Never throws: a layout failure draws `fallback` with
    // TextWrapped (and is not retried until the width or the font size changes).
    void Draw(int replyId, const Md::Document& doc, std::string_view fallback, float width) noexcept;

    // The height Draw takes for this reply at this width (floored) and the current font size
    // (the drawn height once it has been drawn there; tables are measured as ImGui lays them
    // out). -1 if not cached for that width and size. Reads the current font size, so call it
    // where Draw would be called.
    float CachedHeight(int replyId, float width) const noexcept;

    // The height of the last layout built for this reply, at whatever width and font size it
    // was built for: a stand-in for an off-screen reply after a resize or a font change, so
    // that does not rebuild every reply in one frame. -1 if none was ever built (or the last
    // build failed).
    float EstimatedHeight(int replyId) const noexcept;

    // The reply left the 200-entry history.
    void Forget(int replyId) noexcept;

  private:
    std::unordered_map<int, std::shared_ptr<DocLayout>> _cache;
  };
}
