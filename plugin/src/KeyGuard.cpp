#include "KeyGuard.h"

namespace ClaudeChat
{
  float KeyGuard::Adjust(bool typing, std::uint32_t scanCode, float value, float heldSecs) noexcept
  {
    if (scanCode >= _down.size()) {
      return heldSecs;
    }
    if (value > 0.0F) {
      if (heldSecs == 0.0F) {
        _down.set(scanCode, typing); // also clears a key whose release never came (alt-tab while typing)
        return typing ? kHeld : heldSecs;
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
