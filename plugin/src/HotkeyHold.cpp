#include "HotkeyHold.h"

namespace SkyChat
{
  void HotkeyHold::Entered() noexcept
  {
    _waitForUp = true;
    _armed = false;
  }

  bool HotkeyHold::Step(bool down, bool pressed, bool released) noexcept
  {
    if (_waitForUp) {
      _waitForUp = down;
      return false;
    }
    if (pressed) {
      _armed = true;
    }
    if (_armed && released) {
      _armed = false;
      return true;
    }
    return false;
  }
}
