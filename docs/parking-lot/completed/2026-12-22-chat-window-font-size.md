# The chat window should have its own font size setting

_Parked: 2026-12-22_
_Type: enhancement_

## What I noticed

A tester, Skrubby, asked to change the chat's font size, to any value rather than small, medium or large. Today the size comes from SKSE Menu Framework, and changing it there resizes every mod menu that uses the framework.

## References

- plugin/dist/SKSE/Plugins/ClaudeChat.ini
- plugin/src/Look.cpp, plugin/src/Look.h
- plugin/src/Window.cpp
- SKSEMenuFramework.ini: `FontSizeMedium = 32.000000`, `MinFontSize = 12.000000`, `MaxFontSize = 64.000000`

## Notes

- The shape in mind: a base size in `ClaudeChat.ini`, and perhaps a way to change it in the game too.
- Until then, the framework's own menu (F1 by default) has a font size slider, from 12 to 64. This was read from the framework's code and has not been tried in the game.
- The window's spacing is measured in multiples of the body text's size, so it should follow a new size.
- To settle: whether a change made in the game is saved, and where.

## Resolution

Built in 0.3.3, on 2026-12-22. Ctrl+Up and Ctrl+Down change the text size while typing, in steps of 5%, from 50% to 200% of the framework's size. It is saved as `FontPercent` in `ClaudeChat.window.ini`, next to the window's position, where any whole percentage can be typed. It is not in `ClaudeChat.ini`: that file is replaced by an install and can be shared between PCs.
