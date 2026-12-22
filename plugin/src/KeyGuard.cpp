#include "KeyGuard.h"

namespace ClaudeChat
{
  float KeyGuard::Adjust(bool typing, std::uint32_t scanCode, float value, float heldSecs) noexcept
  {
    if (scanCode >= _down.size()) {
      return heldSecs;
    }
    if (value > 0.0F) {
      if (typing && heldSecs == 0.0F) {
        _down.set(scanCode);
        return kHeld;
      }
      return heldSecs; // a repeat: nobody reads it as a press
    }
    if (_down.test(scanCode)) {
      _down.reset(scanCode);
      return 0.0F;
    }
    return heldSecs;
  }
}
