#include "ChatMode.h"

namespace ClaudeChat
{
	Mode NextMode(Mode now, ModeEvent event, bool keepTyping) noexcept
	{
		switch (event) {
		case ModeEvent::Hotkey:
			return now == Mode::Typing ? Mode::Watching : Mode::Typing;
		case ModeEvent::Sent:
			return now == Mode::Typing && !keepTyping ? Mode::Watching : now;
		case ModeEvent::Escape:
			if (now != Mode::Typing) {
				return now;
			}
			return keepTyping ? Mode::Watching : Mode::Closed;
		case ModeEvent::Close:
			return Mode::Closed;
		}
		return now;
	}
}
