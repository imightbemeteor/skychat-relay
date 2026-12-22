#include "LockUndo.h"

namespace ClaudeChat
{
  bool LockUndo::FrameStart(bool typing) noexcept
  {
    _typingThisFrame = typing;
    if (!typing && _taken) {
      _taken = false;
      return true;
    }
    return false;
  }

  bool LockUndo::InWindow() noexcept
  {
    if (_typingThisFrame && !_taken) {
      _taken = true;
      return true;
    }
    return false;
  }

  bool LockUndo::Taken() const noexcept
  {
    return _taken;
  }
}
