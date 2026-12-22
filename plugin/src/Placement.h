#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ClaudeChat
{
  // The text's size, in percent of the framework's font size.
  inline constexpr int kDefaultFontPercent = 100;
  inline constexpr int kMinFontPercent = 50;
  inline constexpr int kMaxFontPercent = 200;

  // One step (5) up or down, within the limits.
  int StepFontPercent(int percent, bool up) noexcept;

  // The chat window's position and size, and its text's size, kept between launches (SKSE Menu
  // Framework keeps no ImGui settings file). Game-free so it can be unit-tested.
  struct Placement
  {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
    int fontPercent = kDefaultFontPercent;
  };

  // Reads `[Window]` `X`, `Y`, `Width` and `Height` (numbers; any key case; `;` and `#` comments).
  // Nothing unless all four are there and the width and height are positive. `FontPercent` may be
  // missing or not a number (the default), and is brought within its limits. Never throws.
  std::optional<Placement> ParsePlacement(std::string_view text) noexcept;
  std::string FormatPlacement(const Placement& placement);

  // Fits a saved placement on the screen it is shown on (the resolution may have changed): no
  // larger than the screen, and inside it.
  Placement FitPlacement(Placement placement, float screenX, float screenY, float screenWidth, float screenHeight) noexcept;

  // Says when to write the placement: once it has differed from the last one written and stayed
  // the same for kSettleMs, so a drag writes once, when it ends, and not every frame.
  class PlacementSaver
  {
  public:
    static constexpr int64_t kSettleMs = 500;

    // written: what is on disk now (the loaded placement), or nothing.
    explicit PlacementSaver(std::optional<Placement> written) noexcept;

    // Call every frame with where the window is; true when the caller writes it now.
    bool Observe(const Placement& current, int64_t nowMs) noexcept;

  private:
    std::optional<Placement> _written;
    std::optional<Placement> _pending;
    int64_t _pendingSince = 0;
  };
}
