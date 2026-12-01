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
		// faces, inside try/catch) when none is cached for this reply or the width changed; on other
		// frames it only reads the cached one. Never throws: a layout failure draws `fallback` with
		// TextWrapped (and is not retried until the width changes).
		void Draw(int replyId, const Md::Document& doc, std::string_view fallback, float width) noexcept;

		// The height Draw takes for this reply at this width (the drawn height once it has been
		// drawn there; tables are measured as ImGui lays them out). -1 if not cached for that width.
		float CachedHeight(int replyId, float width) const noexcept;

		// The reply left the 200-entry history.
		void Forget(int replyId) noexcept;

	private:
		std::unordered_map<int, std::shared_ptr<DocLayout>> _cache;
	};
}
