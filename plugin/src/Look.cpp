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
      Unknown, // not probed yet
      Loaded,
      Failed, // the framework had no font by that name (or the probe could not tell); not tried again
    };

    struct FaceState
    {
      const char* stem; // the file stem in SKSE/Plugins/Fonts; null for Icons
      Status status = Status::Unknown;
      // The font the last push made current. Only compared, never dereferenced, so a stale
      // pointer (the framework rebuilt its atlas) cannot crash; the next push refreshes it.
      im::ImFont* font = nullptr;
      bool inconclusive = false; // Failed because the probe had nothing to tell the cases apart with
    };

    // Indexed by Face. Render thread only.
    std::array<FaceState, 6> g_faces{ {
        { nullptr },                // Icons
        { "IBMPlexSans-Regular" },  // Body
        { "IBMPlexSans-SemiBold" }, // Bold
        { "IBMPlexSans-Italic" },   // Italic
        { "ClaudeChat-Heading" },   // Heading: Plex Sans SemiBold at 40 px (ClaudeChat-Heading.json)
        { "IBMPlexMono-Regular" },  // Mono
    } };
    static_assert(static_cast<std::size_t>(Face::Mono) + 1 == std::tuple_size_v<decltype(g_faces)>);

    im::ImFont* g_iconsFont = nullptr; // BeginFrame's record of the framework's default font
    bool g_iconsMissingLogged = false;
    bool g_probed = false;

    constexpr std::size_t kFirstFileFace = static_cast<std::size_t>(Face::Body);

    // The framework's PushFont by name. False if the wrapper threw: only its std::string can,
    // before the export is called, so nothing was pushed then.
    bool CallPushFont(const char* stem) noexcept
    {
      try {
        SKSEMenuFramework::PushFont(stem);
        return true;
      } catch (...) {
        return false;
      }
    }

    void LogProbe(const FaceState& state) noexcept
    {
      try {
        if (state.status == Status::Loaded) {
          spdlog::info("Font {}: loaded", state.stem);
        } else if (state.inconclusive) {
          spdlog::warn("Font {}: not loaded; falling back (the probe was inconclusive: no other face "
                       "loaded to compare with)",
              state.stem);
        } else {
          spdlog::warn("Font {}: not loaded; falling back", state.stem);
        }
      } catch (...) {}
    }

    // Finds out, once, which file faces the framework has loaded, without reading ImGui's font
    // stack. The framework pushes exactly one font for a loaded name and nothing for an unknown
    // one, so "the current font did not change" is ambiguous: either nothing was pushed, or the
    // face IS the current font (say, chosen as the framework's primary font) and was pushed again.
    //
    // Pass 1 pushes each face by name. A changed font means loaded: record it and pop. An
    // unchanged one is left pending, with possibly one push of the current font on the stack
    // (every such push is the same font, so the current font stays the same through pass 1).
    // Pass 2 tells each pending face apart by first pushing a loaded face whose font differs
    // from the current one, then the pending face by name: if the font changes, the face is
    // loaded (and is the current font), so pass 1 pushed it too: pop three (this push, the
    // helper, pass 1's push; all pass 1 leftovers are the same font, so the count is what
    // matters; two if pass 1's call threw before reaching the framework). If not, pop one (the
    // helper). With no such helper the face is marked Failed and falls back; if it was in fact
    // the current font, pass 1's push stays on the stack, once per session (accepted: it needs
    // every loaded face to be the current font).
    //
    // Must run inside a window (after Begin): ImGui's PushFont touches the current window's
    // draw list.
    void Probe() noexcept
    {
      if (g_probed) {
        return;
      }
      g_probed = true;
      auto* const base = im::GetFont();
      // Whether pass 1's call reached the framework, so may have left a push of `base`.
      std::array<bool, std::tuple_size_v<decltype(g_faces)>> called{};
      for (std::size_t i = kFirstFileFace; i < g_faces.size(); ++i) {
        auto& state = g_faces[i];
        called[i] = CallPushFont(state.stem);
        auto* const after = im::GetFont();
        if (after != base) {
          state.status = Status::Loaded;
          state.font = after;
          im::PopFont();
        }
      }
      im::ImFont* helper = nullptr;
      for (std::size_t i = kFirstFileFace; i < g_faces.size(); ++i) {
        if (g_faces[i].status == Status::Loaded && g_faces[i].font != base) {
          helper = g_faces[i].font;
          break;
        }
      }
      for (std::size_t i = kFirstFileFace; i < g_faces.size(); ++i) {
        auto& state = g_faces[i];
        if (state.status != Status::Unknown) {
          continue;
        }
        if (!helper) {
          state.status = Status::Failed;
          state.inconclusive = true;
          continue;
        }
        im::PushFont(helper);
        CallPushFont(state.stem);
        auto* const after = im::GetFont();
        if (after != helper) {
          state.status = Status::Loaded;
          state.font = after;
          im::PopFont(); // this push
          im::PopFont(); // the helper
          if (called[i]) {
            im::PopFont(); // pass 1's push of the same font
          }
        } else {
          state.status = Status::Failed;
          im::PopFont();
        }
      }
      for (std::size_t i = kFirstFileFace; i < g_faces.size(); ++i) {
        LogProbe(g_faces[i]);
      }
    }

    // ---------------------------------------------------------------------------------------
    // Theme
    // ---------------------------------------------------------------------------------------

    constexpr im::ImVec4 kClear{ 0.0f, 0.0f, 0.0f, 0.0f };
    struct Colour
    {
      im::ImGuiCol index;
      im::ImVec4 value;
      bool seeThrough; // takes kWatchingBgAlpha while watching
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

  void ProbeFaces() noexcept
  {
    Probe();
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
        } catch (...) {}
      }
      return;
    }

    Probe(); // a no-op after the first frame
    auto& state = g_faces[static_cast<std::size_t>(face)];
    if (state.status != Status::Loaded) {
      return;
    }
    if (current == state.font) {
      return; // already current (a nested scope, or it is the framework's own font): nothing to push
    }
    // The probe found the name loaded, and the framework pushes exactly one font for a loaded
    // name, so a call that did not throw pushed one. Its pointer is refreshed each time, in case
    // the framework rebuilt its atlas.
    if (CallPushFont(state.stem)) {
      pushed_ = true;
      state.font = im::GetFont();
    }
  }

  FaceScope::~FaceScope()
  {
    if (pushed_) {
      im::PopFont();
    }
  }

  // ImGui works out the font size from FontGlobalScale when a font is pushed or popped, so the
  // current font is pushed again to take the new scale, and popped once the old one is back.
  SizeScope::SizeScope(int percent) noexcept
  {
    auto* const io = im::GetIO();
    if (!io || percent == 100) {
      return;
    }
    before_ = io->FontGlobalScale;
    io->FontGlobalScale = before_ * static_cast<float>(percent) / 100.0f;
    im::PushFont(im::GetFont());
    pushed_ = true;
  }

  SizeScope::~SizeScope()
  {
    if (pushed_) {
      im::GetIO()->FontGlobalScale = before_;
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
