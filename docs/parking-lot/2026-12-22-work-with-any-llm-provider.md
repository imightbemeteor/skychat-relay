# Make the mod work with any LLM provider

_Parked: 2026-12-22_
_Type: idea_

## What I noticed

The mod only works with Claude Code today. It would be good if the bulk of it worked no matter which LLM provider the user has, so more people could use it. Capabilities specific to one LLM are still fine on top of that.

## References

- plugin/src/LinkProtocol.h and claude-plugin/server/src/protocol.ts (the messages between the game and a session)
- claude-plugin/server/src/index.ts, relay.ts and watch.ts (the MCP server and the watcher)
- claude-plugin/commands/connect.md, claude-plugin/.claude-plugin/plugin.json
- plugin/src/Working.cpp (the working line's verbs, some of them Claude Code's own)

## Notes

- The user's words: "i wonder if we can make the mod LLM agnostic? i still think LLM-specific capabilities are fine, but i wonder if we can make the bulk of it work no matter what provider the user has."
- The game side and the session side already talk only through a named pipe carrying JSON lines, and the link server is an ordinary MCP server.
- Tied to Claude Code as far as this conversation showed: loading as a Claude Code plugin, the slash commands, and the Monitor tool that delivers the player's messages to the session.
- Also Claude-specific: texts such as "Claude is working" and "Claude replied". The names became neutral with the rename to SkyChat (0.4.0).
- Open question: does "any provider" mean other coding agents that can use MCP servers, or talking to a provider's API directly, without an agent?
- Related: [easier setup](completed/2026-12-22-easiest-possible-setup.md), since both change what a user has to install.
