#pragma once

// The chat window's look (spec section 3: the Claude Code panel in VS Code, dark theme): the
// palette, the fonts and the theme, pushed around our own window only so the framework's theme
// on its other windows is untouched. DLL only: it needs the framework's ImGui.

#include <atomic>
#include <cstdint>
#include <filesystem>

// Expects <atomic>, <filesystem> and CommonLibSSE's RE::InputEvent (the PCH) before it.
#include <SKSEMenuFramework.h>

namespace ClaudeChat::Look
{
  // 0xRRGGBB and an alpha as an ImGui colour.
  constexpr ImGuiMCP::ImVec4 Rgb(std::uint32_t rgb, float alpha = 1.0f)
  {
    return ImGuiMCP::ImVec4{ static_cast<float>((rgb >> 16) & 0xFF) / 255.0f, static_cast<float>((rgb >> 8) & 0xFF) / 255.0f,
      static_cast<float>(rgb & 0xFF) / 255.0f, alpha };
  }

  // The same colour packed for a draw list (IM_COL32's layout, rounded as ImGui does).
  constexpr ImGuiMCP::ImU32 ToU32(const ImGuiMCP::ImVec4& colour)
  {
    const auto channel = [](float v) {
      const float clamped = v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
      return static_cast<ImGuiMCP::ImU32>(clamped * 255.0f + 0.5f);
    };
    return IM_COL32(channel(colour.x), channel(colour.y), channel(colour.z), channel(colour.w));
  }

  // The palette (spec section 3). All opaque; the window's see-through level is ThemeScope's.
  inline constexpr ImGuiMCP::ImVec4 kWindowBg = Rgb(0x181818);
  inline constexpr ImGuiMCP::ImVec4 kBox = Rgb(0x313131);   // user message box, prompt box, inline code chip
  inline constexpr ImGuiMCP::ImVec4 kPanel = Rgb(0x2b2b2b); // code block, quote band, timeline line
  inline constexpr ImGuiMCP::ImVec4 kText = Rgb(0xcccccc);
  inline constexpr ImGuiMCP::ImVec4 kDim = Rgb(0x9d9d9d);   // timestamps, delivery state, timeline dots
  inline constexpr ImGuiMCP::ImVec4 kFaint = Rgb(0x828282); // placeholder, seconds
  inline constexpr ImGuiMCP::ImVec4 kLink = Rgb(0x3aaafc);
  inline constexpr ImGuiMCP::ImVec4 kBannerBg = Rgb(0x2a3043);
  inline constexpr ImGuiMCP::ImVec4 kBannerText = Rgb(0x8b98be);
  inline constexpr ImGuiMCP::ImVec4 kAccent = Rgb(0xd97757); // spinner, prompt border while typing, send button
  // Not in the palette: a step lighter than kBox, for hovered buttons, answer chips and grips.
  inline constexpr ImGuiMCP::ImVec4 kBoxHover = Rgb(0x3c3c3c);
  // Not in the palette: bold and headings when their face did not load (the text grey at full
  // brightness; spec section 3's fallback).
  inline constexpr ImGuiMCP::ImVec4 kBright = Rgb(0xffffff);

  // The window background's alpha while watching (typing: opaque). 35% was a touch too light to
  // read over the game.
  inline constexpr float kWatchingBgAlpha = 0.5f;

  // Icons: the framework's default font, which carries the merged FontAwesome glyphs. The others
  // are our own TTFs in SKSE/Plugins/Fonts, loaded by the framework under their file stems.
  enum class Face
  {
    Icons,
    Body,
    Bold,
    Italic,
    Heading,
    Mono
  };

  // Call once per frame before our window's Begin: records the current font (the framework's
  // default, when our render callback starts) as the Icons face. Never throws.
  void BeginFrame() noexcept;

  // Once per session, on the first call: finds out which of the five file faces the framework has
  // loaded (pushing and popping each, balanced), and logs one line per face, "Font <stem>: loaded"
  // or "Font <stem>: not loaded; falling back". Call inside our window, right after Begin and
  // before any FaceScope (ImGui's PushFont needs a current window); FaceScope also calls it, as a
  // safety net. Render thread only; never throws.
  void ProbeFaces() noexcept;

  // Pushes a face for its lifetime if it is loaded and not already current, and pops only what it
  // pushed. A face that did not load pushes nothing: the text falls back to the current font, and
  // the framework is not asked for it again. Render thread only; never throws.
  class FaceScope
  {
  public:
    explicit FaceScope(Face face) noexcept;
    ~FaceScope();
    FaceScope(const FaceScope&) = delete;
    FaceScope& operator=(const FaceScope&) = delete;

    bool pushed() const { return pushed_; }

  private:
    bool pushed_ = false;
  };

  // Scales every font for its lifetime, in all windows and child windows drawn meanwhile, and puts
  // the framework's own scale back. Call inside our window, before any FaceScope. Never throws.
  class SizeScope
  {
  public:
    explicit SizeScope(int percent) noexcept;
    ~SizeScope();
    SizeScope(const SizeScope&) = delete;
    SizeScope& operator=(const SizeScope&) = delete;

  private:
    float before_ = 1.0f;
    bool pushed_ = false;
  };

  // Pushes the window's colours and style variables for its lifetime and pops exactly those: the
  // same counts while typing and watching, only the alphas differ. Wrap our window's Begin and End
  // in it, so the window, its title bar and children pick it up. Never throws.
  class ThemeScope
  {
  public:
    explicit ThemeScope(bool watching) noexcept;
    ~ThemeScope();
    ThemeScope(const ThemeScope&) = delete;
    ThemeScope& operator=(const ThemeScope&) = delete;
  };
}
