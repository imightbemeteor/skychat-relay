#include "EnterKey.h"

namespace ClaudeChat
{
  NewlineAction OnNewlineChar(bool enterDown, bool enterFresh) noexcept
  {
    if (!enterDown) {
      return NewlineAction::Keep;
    }
    return enterFresh ? NewlineAction::Send : NewlineAction::Drop;
  }
}
