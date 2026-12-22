#include "ChatMode.h"

namespace ClaudeChat
{
  Mode NextMode(Mode now, ModeEvent event) noexcept
  {
    switch (event) {
    case ModeEvent::Hotkey:
      return now == Mode::Typing ? Mode::Watching : Mode::Typing;
    case ModeEvent::Escape:
      return now == Mode::Typing ? Mode::Watching : now;
    case ModeEvent::Close:
      return Mode::Closed;
    }
    return now;
  }
}
