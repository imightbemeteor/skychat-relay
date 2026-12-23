# SkyChat Relay

A chat window inside Skyrim SE for talking to an AI coding agent you already have open on the same PC. It works with Claude Code today, in the VS Code panel or in a terminal.

You type in the window in the game. The agent's session receives it as a request from the game window, and Claude's replies, its status and its answer buttons come back to the window. You can stay in the game while Claude works.

Setting it up on another PC: see [SETUP.md](SETUP.md).

## Prerequisites

- Node 22.18 or newer.
- Claude Code, in the VS Code panel or a terminal. On Windows, Git Bash must be installed.
- For the game side only: SKSE Menu Framework 3.x (Nexus mod 120352).

## Install the Claude Code plugin

### Allow rules

A plugin cannot give itself permission. Without allow rules, the first connect asks once for each of the plugin's three tools and once for the watcher; you can answer each with the option that stops asking. To skip those prompts, add these rules to the `permissions` block of `~/.claude/settings.json` (for every project) or of a project's `.claude/settings.local.json` (for that project only):

```json
{
  "permissions": {
    "allow": [
      "mcp__plugin_skychat_link__connect",
      "mcp__plugin_skychat_link__reply",
      "mcp__plugin_skychat_link__disconnect",
      "Bash(node \"<path to this repo>/claude-plugin/server/src/watch.ts\" *)"
    ]
  }
}
```

The first three are the link server's tools, under the name Claude Code gives a plugin's MCP tools. The last one is the watch command: the Monitor tool follows the same rules as Bash. `connect` prints the command as `node "<path>/watch.ts" <pipe name> <token>`, with forward slashes in the path, so write the path that way. This exact rule form has not been tested against a prompt (the try-out ran without allow rules).

Permission prompts for anything else Claude does stay in Claude Code. They are never answered from the game.

## Game plugin

### What it needs

- Skyrim SE 1.6.1170, the only version tested, with SKSE and Address Library.
- Skyrim VR: most likely not compatible.
- SKSE Menu Framework 3.x (Nexus mod 120352).

### Install

1. Close Skyrim.
2. Copy `dist/SkyChat Relay` into the MO2 instance's `mods` folder, or install the zip through MO2 and name the mod `SkyChat Relay`. Replacing an installed copy resets `SkyChat.ini`, so note a changed hotkey first.
3. Refresh MO2 and enable the mod.

### Use

To change the hotkey, edit `SKSE/Plugins/SkyChat.ini` and restart the game. `Key` is a DirectInput scan code (0x44 is F10) and `Modifier` is `none`, `shift`, `ctrl` or `alt`. A missing file or a bad value gives Shift+F10. It is not Shift+F8 because PGLite opens on F8 whether or not Shift is held, so both menus opened and PGLite took some of the input (found 2026-11-28). From closed or watching, any key works, on its key-down. Only hiding the window while typing needs an F-key, Pause or Scroll Lock, and it happens on the key-up. With any other key, `/close` and the title bar's X close it from typing.

To keep the window from opening when a session asks to connect, set `OpenOnConnect = false` under `[Window]` in the same file and restart the game. You then get the HUD notice instead. An older file without the setting counts as `true`.

## Licence

GPL-3.0-or-later (`LICENSE`), with the additional permissions in `LICENSE-EXCEPTIONS.md`, which allow it to be linked with Skyrim. CommonLibSSE NG, which is built into the plugin, requires this. `THIRD-PARTY-NOTICES.txt` has the notices of the libraries in the DLL. Whoever gets the DLL must also be able to get the source it was built from.
