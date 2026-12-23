# Slash commands could work in the in-game chat window

_Parked: 2026-12-22_
_Type: idea_

## What I noticed

Slash commands typed in the game's chat window reach Claude as plain text. It could be useful to allow some of them, or to create some just for the relay. For example, `/exit` would close the chat window completely.

## References

- claude-plugin/commands/connect.md
- plugin/src/Window.cpp

## Notes

- The user's wording: "perhaps we can allow some slash commands or create some just for the relay. for example, `/exit` would be nice to close the chat window completely".
- Today Claude can usually run a skill that a message names, but Claude Code's built-in commands (`/clear`, `/compact`, `/model`) only work in Claude Code itself.
- `/exit` would act on the window, so it is a command for the mod and not for Claude.

## Resolution

Built for 0.5.0, on 2026-12-23, as commands for the window only: `/close`, `/return`, `/disconnect` and `/help`, each with a short form. `/exit` was dropped, since it could mean any of the first three. A command is one only when it is the whole message; everything else, other slash commands included, still goes to Claude as text.
