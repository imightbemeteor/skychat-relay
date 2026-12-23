# Setting up SkyChat Relay on another PC

SkyChat Relay is a chat window inside Skyrim. Whatever you type in it goes to a Claude Code session you have open on the same PC, and Claude's replies show up in the window. It has two parts:

- **In the game:** `SkyChat.dll`, an SKSE plugin installed as an MO2 mod. It needs **SKSE Menu Framework 3**, which draws the window, and Address Library.
- **In Claude Code:** the plugin `skychat`, in this repo's `claude-plugin/` folder. It adds a small Node server (the link server, MCP server `link`) to each session it is loaded in, and the commands `/skychat:connect` and `/skychat:disconnect`. You load it from the folder by its path.

The two talk over a named pipe, `\\.\pipe\SkyChat.v1`, that only your Windows user can open. Each time a session connects, the window asks you to Allow it.

This file is written so that your Claude session can walk you through the setup. Open Claude Code in this repo's folder and say: "Read SETUP.md and help me set this up." Before doing anything, Claude should ask you the questions in step 1.

Claude: don't assume any path in this file or in the README; `<path to this repo>` and the like are placeholders. Work from the answers to step 1, check each step before moving on, and stop and ask whenever something doesn't match what this file expects.

## 1. Ask first

1. **Where is this repo checked out?** Run `git rev-parse --show-toplevel` from it. This is `<path to this repo>` below.
2. **Where is the MO2 instance, and what is the profile called?** Check that `ModOrganizer.ini` and `profiles\<profile>\modlist.txt` exist there.
3. **Which Claude Code session will you chat with, and where does it run?** The VS Code panel or a terminal, and which folder it starts in. That is the folder Claude works in while you play. Any folder works; a workspace whose `CLAUDE.md` holds the project's rules gives Claude those rules too.
4. **Is Skyrim running right now?** Run `tasklist` and look for `SkyrimSE.exe` or `skse64_loader.exe`. Never change anything in the instance while it is running.

## 2. Check the prerequisites

Check each of these, and report what's missing before going on:

- **Node 22.18 or newer:** `node -v`. An older one cannot run the link server, which is TypeScript that Node runs directly.
- **Claude Code:** `claude --version` in a terminal, or the Claude Code extension's version in VS Code's Extensions view. Loading the plugin by path in the VS Code panel needs v2.1.280 or later.
- **Git Bash** (part of Git for Windows): `git --version`. On Windows, Claude Code offers the Monitor tool, which the chat's watcher runs in, only when Git Bash is installed.
- **Skyrim SE 1.6.1170 with SKSE.**
  - 1.6.1170 is the only version tested. The plugin finds the game's functions through Address Library and is built for 1.5.97, 1.6 and 1.7 (up to 1.7.104), but nobody has tried the others yet.
  - Skyrim VR is most likely not compatible, and the developers have no VR hardware to test with.
  - On another version, use the SKSE, Address Library and SKSE Menu Framework made for it.
  - If the game has been run before, `skse64.log` in the SKSE log folder names the runtime. That folder is `Documents\My Games\Skyrim Special Edition\SKSE`; OneDrive may move `Documents`.
- **In the MO2 instance's `mods` folder**, each enabled in the profile:
  - `Address Library for SKSE Plugins`
  - `SKSE Menu Framework` (3.x)
  - `SkyChat Relay` (step 4)

  devbench is not needed for the chat. A session may still use devbench's tools for its own work.

  To see which are enabled, read `profiles\<profile>\modlist.txt` (a `+` in front means enabled). Don't edit that file yourself: MO2 overwrites it. Ask the user to tick the mod in MO2's left pane.

## 3. The Claude Code plugin

### Install the link server's packages

From the repo:

```powershell
cd claude-plugin/server
npm install
```

The plugin loads from this folder in place, so the packages must be here.

### Load the plugin by its path

Use the absolute path of the checkout. Claude Code skips a relative path here.

**In a terminal session**, start Claude Code with the `--plugin-dir` flag:

```powershell
claude --plugin-dir "<path to this repo>/claude-plugin"
```

The plugin loads for that session only, so start every chat session this way.

**In a VS Code panel session** there is no command line to add a flag to. Claude Code reads the same path from the environment variable `CLAUDE_CODE_PLUGIN_DIRS`, and the Claude Code extension's `claudeCode.environmentVariables` setting passes environment variables to the panel's sessions. This worked in a try-out; if the plugin does not appear, reload the VS Code window, then start a new conversation.

1. In VS Code, open the user `settings.json` (Command Palette, **Preferences: Open User Settings (JSON)**).
2. Add this entry, with each backslash of the path doubled:

   ```json
   "claudeCode.environmentVariables": [
     { "name": "CLAUDE_CODE_PLUGIN_DIRS", "value": "<path to this repo>\\claude-plugin" }
   ]
   ```

   If the setting is already there, add the object to its list instead.
3. Start a new conversation in the panel. If the plugin does not appear, run **Developer: Reload Window** from the Command Palette and start a new conversation again.

This folder is not a plugin marketplace (it has no `marketplace.json`), so `/plugin marketplace add` does not take it.

**Check that it loaded:** type `/mcp` in the session and look for `plugin:skychat:link` as connected, and type `/` to find `/skychat:connect` and `/skychat:disconnect`.

### Fallback: register the link server in the project

Use this only if the plugin cannot be loaded by its path in a VS Code panel session. It gives the session the same link server, without the plugin's commands.

1. In the folder the session starts in (step 1, question 3), add this to `.mcp.json`, creating the file if needed. Use forward slashes:

   ```json
   {
     "mcpServers": {
       "link": {
         "command": "node",
         "args": ["<path to this repo>/claude-plugin/server/src/index.ts"]
       }
     }
   }
   ```

   This is a local edit. If that folder is a repository others use, don't commit it.
2. Start a new conversation. Claude Code asks once whether to use the project's MCP server `link`; approve it. `/mcp` then lists `link`.
3. To connect, tell the session: "Read `<path to this repo>/claude-plugin/commands/connect.md` and do what it says." To disconnect, the same with `disconnect.md`.

With this fallback the server's tools are named `mcp__link__connect`, `mcp__link__reply` and `mcp__link__disconnect`. This fallback has not been tried; the plugin route above has.

### Allow rules

A plugin cannot give itself permission. Without these rules, the first connect asks once for each of the plugin's three tools and once for the watcher, and you can answer each with the option that stops asking. With them, it does not ask.

Add the rules to the `permissions` block of `~/.claude/settings.json` (every project) or of the session folder's `.claude/settings.local.json` (that folder only). In the VS Code panel you can also type `/`, select **Permissions**, and add them there.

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

- The first three are the link server's tools. Claude Code names a plugin's MCP tools `mcp__plugin_<plugin>_<server>__<tool>`. With the fallback above, use `mcp__link__connect`, `mcp__link__reply` and `mcp__link__disconnect` instead (this form was confirmed in the try-out, when the plugin was named `skyrim-chat`; the fallback names were not tried).
- The last one is the watch command that `connect` hands the session. The Monitor tool follows the same permission rules as Bash, so a Bash rule covers it. `connect` prints the command as `node "<path>/watch.ts" <pipe name> <token>`, with forward slashes in the path, so write the path that way. This exact rule form has not been tested against a prompt (the try-out ran without allow rules).

Permission prompts for anything else Claude does stay in Claude Code. They are never answered from the game.

## 4. The plugin in the game

Build output isn't committed (`dist/` is ignored), so get `SkyChat Relay` one of these ways:

1. **On a PC that shares the instance's `mods` folder with the author's, it's already there.** Nordic Souls PBR development shares it this way. Check that `mods\SkyChat Relay\SKSE\Plugins\SkyChat.dll` exists, with `SkyChat.ini` beside it, and that `SKSE Menu Framework` arrived the same way.
   - New builds the author installs then reach this PC on their own, so don't build or copy a DLL over a shared one. A mod under a new name, such as `SkyChat Relay` after `SkyChat`, still has to be ticked in MO2 (see "Coming from SkyChat 0.4.0" below).
   - `SkyChat.ini` is shared too, so a hotkey change applies on both PCs. Agree a change with the author first.
   - The window's saved position (`SkyChat.window.ini`) is per machine, because it lives in the SKSE log folder, not in `mods`.
2. **Otherwise the author can send the mod, as a zip or a folder.** Do this with Skyrim closed.
   - Zip: in MO2, use **Install a new mod from an archive**, and name the mod `SkyChat Relay`. Replacing an installed copy resets `SkyChat.ini`, so note a changed hotkey first.
   - Folder: copy `SkyChat Relay` into `mods\`.
3. **Last resort: build it.**
   - Run `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-plugin.ps1 -Test`, then `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/package.ps1`, then copy `dist\SkyChat Relay` into `mods\`.
   - This needs Visual Studio 2022, any edition (Build Tools is enough), with the "Desktop development with C++" workload, including its CMake tools and vcpkg. A newer Visual Studio may be installed too; the script does not use it.
   - The first build compiles CommonLibSSE-NG through vcpkg and takes a long time.
   - Keep the repo in a short path; a long one breaks that build.

Then ask the user to refresh MO2 (F5) and enable `SkyChat Relay`.

**The hotkey is Shift+F10.**

- To change it, edit `SkyChat.ini` (`Key` is a DirectInput scan code, plus a `Modifier`).
- `OpenOnConnect = false` in the same file keeps the window from opening when a session asks to connect.
- In this list, F8 (PGLite) and Shift+Enter (Community Shaders' Effects 11 editor) are taken. Plain F10 is Community Shaders' performance overlay; the chat is built to stay clear of it.

**Each connecting session must be allowed in the window.** No setting turns that off.

It's a personal dev tool, so disable `SkyChat Relay` before any Wabbajack compile.

## 5. Test without the game

The fake game serves a pipe of its own, `\\.\pipe\SkyChat.fake`. A session uses the game's pipe only when Skyrim serves it, so point the session at the fake game first: add `SKYCHAT_PIPE` with the value `\\.\pipe\SkyChat.fake` where you set `CLAUDE_CODE_PLUGIN_DIRS` (step 3; in JSON each backslash is doubled), and start a new session. Remove it again before connecting to the real game.

1. **A terminal**, in the repo: `node scripts/fake-game.ts`. It prints `[fake-game] pipe \\.\pipe\SkyChat.fake` and `[fake-game] listening`.
2. **The session** (with the plugin loaded, step 3): run `/skychat:connect`, or with the fallback, ask it to follow `connect.md`.
3. **The fake game** prints `[request] <name>` and `[fake-game] type /allow or /refuse`. Type `/allow`.
   - Right: `[fake-game] allowed` and `[session] connected`, then `[status] ready` and `[assistant] Connected to <name>`, in either order.
   - If Claude Code asks for permission now, that is the first connect without allow rules (step 3). Answer it in Claude Code.
   - If no `[request]` comes, check `/mcp` in the session: the link server is not loaded.
4. **Type `hello` in the fake game.** Right: `[status] Claude is working` and `[ack] 1`, then `[assistant] ...` with a reply, then `[status] ready`.
5. **Run `/skychat:disconnect`** in the session. About 10 seconds later the fake game prints `[no session] no heartbeat for 10 s`.

When you're done, stop the fake game (Ctrl+C), remove `SKYCHAT_PIPE`, and start a new session. While that variable is set, the session looks for the fake game and never finds Skyrim.

## 6. In the game

1. Launch the game from MO2, then load a save.
2. In the session, run `/skychat:connect`. This can also come first: `connect` keeps looking for the game every 2 seconds for 60 seconds.
3. The chat window opens ready to type, with the request above the prompt box. Click **Allow**. If a HUD notice says "A Claude session wants to connect (Shift+F10 opens the chat window)" instead, press **Shift+F10** first: the window does not open by itself on the main menu or a loading screen.
4. The session replies "Connected to <name>" in the window, and the window's title shows the session's name.
5. Type `hello` and press **Enter**. The window stays ready for the next message, and Claude's reply appears in it.
6. **Escape** (while typing) goes to watching (see-through, and the game has the keys), and **Shift+F10** switches between watching and typing. The **X** in the title bar closes the window.
7. When you're done, run `/skychat:disconnect` in the session, or just close the session or the game.

The README's "Use" section has the full behaviour of the window.

## Coming from SkyChat 0.4.0

The mod's folder was named `SkyChat` in 0.4.0. With Skyrim closed:

1. Install `SkyChat Relay` (section 4 above), then untick or remove `SkyChat` in MO2. Both hold the same files, so with both enabled MO2 loads whichever has priority, which can be the old one.
2. If you changed `SkyChat.ini`, make the same change in the new mod's copy.

The window's position and text size, the commands and the allow rules stay as they are. If the window's title says only `SkyChat`, the old mod is running.

## Coming from Claude Chat Relay (0.3.3 or older)

SkyChat Relay is the new name of Claude Chat Relay. Update the mod and the Claude Code plugin together: an old one and a new one never find each other, and the session says the game was not found. Do this with Skyrim closed.

1. Update this repo's checkout, and start a new Claude Code conversation. The commands are now `/skychat:connect` and `/skychat:disconnect`.
2. Install `SkyChat Relay` (section 4 above) and untick `Claude Chat Relay` in MO2. With both enabled, the same key opens two windows.
3. If you added allow rules, change `skyrim-chat` to `skychat` in them.
4. If you changed the hotkey or `OpenOnConnect`, make the same change in `SkyChat.ini`.
5. To keep the window's position and text size, go to the SKSE log folder (section 2 above) and rename `ClaudeChat.window.ini` to `SkyChat.window.ini`.
6. If you set `CLAUDECHAT_PIPE`, it is now `SKYCHAT_PIPE`.

## If something's wrong

The plugin's log is `SkyChat.log` in the SKSE log folder (step 2), next to `skse64.log`.

| What you see | What it means |
| --- | --- |
| No window on Shift+F10 | Check `skse64.log` for `SkyChat.dll`, and `SkyChat.log` for `Not active: SKSE Menu Framework not found` or `lacks export(s)` (an old SKSE Menu Framework). |
| `Not active: the pipe name is in use` in `SkyChat.log` | Another program held the game's pipe when the game started. Check for a second copy of the game, close whatever holds the pipe, and restart the game. |
| `/skychat:connect` is missing, or `/mcp` has no `plugin:skychat:link` | The plugin is not loaded in this session. Go through step 3 again, and start a new conversation. |
| The session says the game is not running, then that it was not found | Neither the game nor the fake game was serving the pipe within 60 seconds. Start the game and connect again. If the game is running, check that `SKYCHAT_PIPE` is not still set from step 5; remove it and start a new session. |
| The session says `not-the-game` | The session could not confirm that Skyrim serves the pipe, so it sent nothing and stopped. The message names the program that holds the pipe, or says why the check failed. If another program holds it, close that program, restart the game and connect again. |
| The window does not open, and there is no HUD notice | Check that the session's connect call succeeded. |
| The title says `Disconnected`, or a message is `not delivered` at once | No session is allowed, or it has posted nothing for 10 seconds. Connect from the session, and Allow it in the window. |
| Status `session is not listening` | The session is connected, but its watcher stopped. Ask it to start watching again. Messages you sent meanwhile are kept and answered then. |
| Status `no reply yet; check Claude Code` | Claude has worked for 5 minutes with no reply. It is often waiting for a permission answer in Claude Code. Answer it there. |
| The window opens in an odd place or size | Its position and size are saved per machine in `SkyChat.window.ini`, next to `SkyChat.log`. Delete that file (with the game closed) to centre it again. |
| The chat's text is too small or too large | While typing, press **Ctrl+Up** or **Ctrl+Down**. The size is saved per machine in `SkyChat.window.ini`. |
| Another key does something odd with the window open | Another mod uses the same key. Change the hotkey in `SkyChat.ini`. |

## Know before you use it

- **A game message is never your approval.** Claude treats it as a request from the game window, not as you typing in the session. It can ask Claude only for what the session's permission settings already allow without a prompt. Permission prompts are always answered in Claude Code, never from the game.
- **Treat other plugins and programs as trusted.** Only your Windows user can open the pipe, and each session must be allowed in the window. Another SKSE DLL in the game, or a program running as you, can still reach the pipe.
- **Expect rough edges.** The chat works in the game, but it has had little testing. The README's "Tested" section lists what passed and what has not been checked.
