# The character may walk instead of run after opening the chat with Shift+F10

_Parked: 2026-12-22_
_Type: bug_

## What I noticed

Found by reading the code, not seen in game. The window opens while Shift is still held, and from then on the game gets no keyboard input, so it never sees Shift released. Skyrim may go on treating Shift as held, which would leave the character in the wrong walk/run mode until Shift is tapped.

## References

- plugin/src/HotkeyInput.cpp (`IsHotkeyDown`)
- plugin/src/Window.cpp (where typing begins and ends)
- plugin/src/KeyGuard.cpp
- `RE::PlayerControls::runHandler`, `HeldStateHandler::heldStateActive` in CommonLib

## Notes

- The check that decides it: open with Shift+F10, release Shift, leave the window, then move without touching Shift. Try it leaving with Escape, with the X and with Shift+F10.
- Leaving with Shift+F10 is not known to be safe: that Shift press is made while typing, so KeyGuard changes its release.
- One thought is to reset the run handler's held state when typing ends, but that would touch game state from the drawing thread, and be wrong if the player is holding Shift just then.
- Opening on F10's release instead would bring back the clash with Community Shaders' overlay.

## Resolution

Not a real problem: the user tried Shift+F10 and then moving in the game, with no issues (reported 2026-12-23).
