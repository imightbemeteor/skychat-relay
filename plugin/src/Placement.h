#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace ClaudeChat
{
  // The chat window's position and size, kept between launches (SKSE Menu Framework keeps no
  // ImGui settings file). Game-free so it can be unit-tested.
  struct Placement
  {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
  };

  // Reads `[Window]` `X`, `Y`, `Width` and `Height` (numbers; any key case; `;` and `#` comments).
  // Nothing unless all four are there and the width and height are positive. Never throws.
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
