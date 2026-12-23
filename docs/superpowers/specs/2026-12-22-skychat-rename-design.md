# Rename to SkyChat: design

Approved by the user in conversation on 2026-12-22.

## Why

The project should have its lasting name before it is published. The name should not tie it to Claude, because it may work with other agents later. Claude Code stays the only supported agent for now.

## Names

| What | Old | New |
|---|---|---|
| GitHub repo | `ingame-claude-chat` | `skychat-skyrim` |
| Mod (folder, zip, window title, `Docs` folder) | Claude Chat Relay | SkyChat |
| Mod title on a mod site | none yet | SkyChat - In-Game AI Agent Chat |
| Claude Code plugin | `skyrim-chat` | `skychat` |
| Commands | `/skyrim-chat:connect`, `/skyrim-chat:disconnect` | `/skychat:connect`, `/skychat:disconnect` |
| DLL, INI, log, saved window | `ClaudeChat.*` | `SkyChat.*` |
| Heading font | `ClaudeChat-Heading` | `SkyChat-Heading` |
| Pipes | `ClaudeChat.v1`, `.fake`, `.test.*`, `.watch.*` | `SkyChat.*` |
| Environment variable | `CLAUDECHAT_PIPE` | `SKYCHAT_PIPE` |
| Code (namespace, CMake targets and options) | `ClaudeChat`, `claudechat_*`, `CLAUDECHAT_*` | `SkyChat`, `skychat_*`, `SKYCHAT_*` |
| npm packages | `ingame-claude-chat-dev`, `skyrim-chat-link` | `skychat-skyrim-dev`, `skychat-link` |

## What does not change

- Behaviour, and the messages on the pipe.
- The folder `claude-plugin/`: it holds the Claude Code plugin, so its name is accurate.
- The MCP server's name, `link`.
- Texts about Claude itself, such as "Claude is working". Agent profiles (parked) may replace them later.
- History: `docs/superpowers/`, closed parked items, and the dated entries under "Tested" in the README.

## Approaches

1. **One name everywhere, in one release (picked).** Nothing is published, so only the user's own PCs have to change.
2. Rename only what people see, and keep `ClaudeChat` in the code, files and pipe. Less to change now, but the DLL, INI and log are visible to users too, and renaming them after publishing is harder.
3. A name from Skyrim's lore, such as Courier. Neutral, but it says less about what the mod does.

## Constraints

- The mod and the Claude Code plugin must be updated together. They find each other by the pipe's name, so an old one and a new one never connect.
- No code to migrate old settings. There are too few installs to need it; SETUP.md lists the steps.
- The version becomes 0.4.0, to mark that both halves change.
