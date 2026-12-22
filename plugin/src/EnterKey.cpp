#include "EnterKey.h"

namespace ClaudeChat
{
  NewlineAction OnNewlineChar(bool enterDown, bool enterFresh, bool shift) noexcept
  {
    if (!enterDown) {
      return NewlineAction::Keep;
    }
    if (!enterFresh) {
      return NewlineAction::Drop;
    }
    return shift ? NewlineAction::Keep : NewlineAction::Send;
  }
}
