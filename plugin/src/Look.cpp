#include "Look.h"

#include <array>
#include <cstddef>
#include <iterator>

namespace ClaudeChat::Look
{
	namespace
	{
		namespace im = ImGuiMCP;

		// ---------------------------------------------------------------------------------------
		// Fonts
		// ---------------------------------------------------------------------------------------

		enum class Status
		{
			Unknown,  // not used yet
			Loaded,
			Failed,  // the framework had no font by that name; not tried again
		};

		struct FaceState
		{
			const char* stem;  // the file stem in SKSE/Plugins/Fonts; null for Icons
			Status status = Status::Unknown;
			// The font the last push made current. Only compared, never dereferenced, so a stale
			// pointer (the framework rebuilt its atlas) cannot crash; the next push refreshes it.
			im::ImFont* font = nullptr;
		};

		// Indexed by Face. Render thread only.
		std::array<FaceState, 6> g_faces{ {
			{ nullptr },                 // Icons
			{ "IBMPlexSans-Regular" },   // Body
			{ "IBMPlexSans-SemiBold" },  // Bold
			{ "IBMPlexSans-Italic" },    // Italic
			{ "ClaudeChat-Heading" },    // Heading: Plex Sans SemiBold at 40 px (ClaudeChat-Heading.json)
			{ "IBMPlexMono-Regular" },   // Mono
		} };
		static_assert(static_cast<std::size_t>(Face::Mono) + 1 == std::tuple_size_v<decltype(g_faces)>);

		im::ImFont* g_iconsFont = nullptr;  // BeginFrame's record of the framework's default font
		bool g_iconsMissingLogged = false;

		void LogFirstUse(const FaceState& state) noexcept
		{
			try {
				if (state.status == Status::Loaded) {
					spdlog::info("Font {}: loaded", state.stem);
				} else {
					spdlog::warn("Font {}: not loaded; falling back", state.stem);
				}
			} catch (...) {
			}
		}

		// ---------------------------------------------------------------------------------------
		// Theme
		// ---------------------------------------------------------------------------------------

		constexpr im::ImVec4 kClear{ 0.0f, 0.0f, 0.0f, 0.0f };
		// Not in the palette: a step lighter than kBox, for hovered buttons and grips.
		constexpr im::ImVec4 kBoxHover = Rgb(0x3c3c3c);

		struct Colour
		{
			im::ImGuiCol index;
			im::ImVec4 value;
			bool seeThrough;  // takes kWatchingBgAlpha while watching
		};

		// The title bar takes the window background, as the panel's header does.
		constexpr Colour kColours[] = {
			{ im::ImGuiCol_WindowBg, kWindowBg, true },
			{ im::ImGuiCol_TitleBg, kWindowBg, true },
			{ im::ImGuiCol_TitleBgActive, kWindowBg, true },
			{ im::ImGuiCol_TitleBgCollapsed, kWindowBg, true },
			{ im::ImGuiCol_ChildBg, kClear, false },
			{ im::ImGuiCol_Border, kPanel, false },
			{ im::ImGuiCol_BorderShadow, kClear, false },
			{ im::ImGuiCol_FrameBg, kBox, false },
			{ im::ImGuiCol_FrameBgHovered, kBox, false },
			{ im::ImGuiCol_FrameBgActive, kBox, false },
			{ im::ImGuiCol_Text, kText, false },
			{ im::ImGuiCol_TextDisabled, kDim, false },
			{ im::ImGuiCol_Button, kBox, false },
			{ im::ImGuiCol_ButtonHovered, kBoxHover, false },
			{ im::ImGuiCol_ButtonActive, kPanel, false },
			{ im::ImGuiCol_ScrollbarBg, kClear, false },
			{ im::ImGuiCol_ScrollbarGrab, kBox, false },
			{ im::ImGuiCol_ScrollbarGrabHovered, kBoxHover, false },
			{ im::ImGuiCol_ScrollbarGrabActive, kBoxHover, false },
			{ im::ImGuiCol_Separator, kPanel, false },
			{ im::ImGuiCol_ResizeGrip, kBox, false },
			{ im::ImGuiCol_ResizeGripHovered, kBoxHover, false },
			{ im::ImGuiCol_ResizeGripActive, kDim, false },
			{ im::ImGuiCol_TextSelectedBg, Rgb(0x3aaafc, 0.35f), false },
		};

		struct FloatVar
		{
			im::ImGuiStyleVar index;
			float value;
		};

		struct Vec2Var
		{
			im::ImGuiStyleVar index;
			im::ImVec2 value;
		};

		// Sized for the framework's 32 px font.
		constexpr FloatVar kFloatVars[] = {
			{ im::ImGuiStyleVar_WindowRounding, 10.0f },
			{ im::ImGuiStyleVar_ChildRounding, 8.0f },
			{ im::ImGuiStyleVar_FrameRounding, 8.0f },
			{ im::ImGuiStyleVar_ScrollbarRounding, 8.0f },
			{ im::ImGuiStyleVar_WindowBorderSize, 1.0f },
			{ im::ImGuiStyleVar_ChildBorderSize, 1.0f },
			{ im::ImGuiStyleVar_FrameBorderSize, 0.0f },
		};

		// WindowPadding is the child windows' padding too.
		constexpr Vec2Var kVec2Vars[] = {
			{ im::ImGuiStyleVar_WindowPadding, im::ImVec2{ 16.0f, 12.0f } },
			{ im::ImGuiStyleVar_FramePadding, im::ImVec2{ 12.0f, 8.0f } },
		};

		constexpr int kColourCount = static_cast<int>(std::size(kColours));
		constexpr int kStyleVarCount = static_cast<int>(std::size(kFloatVars) + std::size(kVec2Vars));
	}

	void BeginFrame() noexcept
	{
		g_iconsFont = im::GetFont();
	}

	FaceScope::FaceScope(Face face) noexcept
	{
		auto* const current = im::GetFont();
		if (face == Face::Icons) {
			if (g_iconsFont && current != g_iconsFont) {
				im::PushFont(g_iconsFont);
				pushed_ = true;
			} else if (!g_iconsFont && !g_iconsMissingLogged) {
				g_iconsMissingLogged = true;
				try {
					spdlog::warn("Font icons: none recorded (BeginFrame not called); falling back (logged once)");
				} catch (...) {
				}
			}
			return;
		}

		auto& state = g_faces[static_cast<std::size_t>(face)];
		if (state.status == Status::Failed) {
			return;
		}
		if (state.status == Status::Loaded && current == state.font) {
			return;  // already current (a nested scope): nothing to push or pop
		}
		// The framework pushes nothing for a name it has not loaded (and logs a warning), so success
		// is the current font changing. Only the std::string the wrapper builds can throw, before
		// the export is called; nothing is pushed then, and the comparison below says so.
		try {
			SKSEMenuFramework::PushFont(state.stem);
		} catch (...) {
		}
		auto* const after = im::GetFont();
		pushed_ = after != current;
		if (pushed_) {
			state.font = after;
		}
		if (state.status == Status::Unknown) {
			state.status = pushed_ ? Status::Loaded : Status::Failed;
			LogFirstUse(state);
		}
	}

	FaceScope::~FaceScope()
	{
		if (pushed_) {
			im::PopFont();
		}
	}

	ThemeScope::ThemeScope(bool watching) noexcept
	{
		for (const auto& colour : kColours) {
			auto value = colour.value;
			if (watching && colour.seeThrough) {
				value.w = kWatchingBgAlpha;
			}
			im::PushStyleColor(colour.index, value);
		}
		for (const auto& var : kFloatVars) {
			im::PushStyleVar(var.index, var.value);
		}
		for (const auto& var : kVec2Vars) {
			im::PushStyleVar(var.index, var.value);
		}
	}

	ThemeScope::~ThemeScope()
	{
		im::PopStyleVar(kStyleVarCount);
		im::PopStyleColor(kColourCount);
	}
}
