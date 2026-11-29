# Setting up Claude Chat on another PC

Claude Chat is a chat window inside Skyrim. Whatever you type in it goes to a Claude Code session running on the same PC, and Claude's replies show up in the window. It has two parts:

- **In the game:** `ClaudeChat.dll`, an SKSE plugin installed as an MO2 mod. It needs two other mods:
  - **devbench**, a small server that runs inside the game
  - **SKSE Menu Framework 3**, which draws the window
- **On the PC:** a small Node server, in this repo's `server/` folder. Claude Code starts it when you launch a chat session with `scripts\chat-session.ps1`.

This file is written so that your Claude session can walk you through the setup. Open Claude Code in this repo's folder and say: "Read SETUP.md and help me set this up." Before doing anything, Claude should ask you the questions in step 1.

Claude: the README's paths (`c:\repos\imightbemeteor\...`) are the author's. Don't assume them here. Work from the answers to step 1, check each step before moving on, and stop and ask whenever something doesn't match what this file expects.

## 1. Ask first

1. **Where is this repo checked out?** Run `git rev-parse --show-toplevel` from it.
2. **Where is the MO2 instance, and what is the profile called?** Nordic Souls PBR development uses `C:\Games\Modding\NS3 PBR`, profile `Nordic Souls PBR`, on every machine. Ask anyway, and check that `ModOrganizer.ini` and `profiles\<profile>\modlist.txt` exist there.
3. **Which folder should the chat session start in?** This is the folder Claude works in while you play.
   - The author uses their modlist workspace repo, whose CLAUDE.md holds the project's rules.
   - Without one, any folder works, such as an empty `C:\repos\skyrim-chat`. The session then knows only what the gamechat server tells it.
4. **Is Skyrim running right now?** Run `tasklist` and look for `SkyrimSE.exe` or `skse64_loader.exe`. Never change anything in the instance while it is running.

## 2. Check the prerequisites

Check each of these, and report what's missing before going on:

- **Node 22 or newer:** `node -v`.
- **Claude Code:** `claude --version`. It was tested on 2.1.318. The chat uses Claude Code's channels, which are a research preview, so an older version may not have them.
- **Skyrim SE 1.6.1170 with SKSE.**
  - The plugin works on any version through Address Library, but 1.6.1170 is the only one tested.
  - If the game has been run before, `skse64.log` in the SKSE log folder names the runtime. That folder is `Documents\My Games\Skyrim Special Edition\SKSE`; OneDrive may move `Documents`.
- **In the MO2 instance's `mods` folder**, each enabled in the profile:
  - `Address Library for SKSE Plugins`
  - `SKSE Menu Framework` (3.x)
  - `DevBench` (Nexus mod 181326). It isn't part of the Nordic Souls release, so an instance without it needs it installed.
  - `Claude Chat` (step 4)

  To see which are enabled, read `profiles\<profile>\modlist.txt` (a `+` in front means enabled). Don't edit that file yourself: MO2 overwrites it. Ask the user to tick the mod in MO2's left pane.

## 3. The server

From the repo:

    cd server
    npm install

Then point the launcher's MCP config at this checkout.
- `scripts\gamechat.mcp.json` holds an absolute path to `server/src/index.js`, and it's the author's path.
- Change it to this checkout's path. Use forward slashes, for example `C:/repos/ingame-claude-chat/server/src/index.js`.
- This is a local edit: don't commit it.
- `chat-session.ps1` refuses to start until the path exists.

## 4. The plugin in the game

Build output isn't committed (`dist/` is ignored), so get `Claude Chat` one of these ways:

1. **On a PC that shares the instance's `mods` folder with the author's, it's already there.** Nordic Souls PBR development shares it this way. Check that `mods\Claude Chat\SKSE\Plugins\ClaudeChat.dll` exists, with `ClaudeChat.ini` beside it, and that `DevBench` and `SKSE Menu Framework` arrived the same way.
   - New builds the author installs then reach this PC on their own, so don't build or copy a DLL over a shared one.
   - `ClaudeChat.ini` is shared too, so a hotkey change applies on both PCs. Agree a change with the author first.
   - The window's saved position (`ClaudeChat.window.ini`) is per machine, because it lives in the SKSE log folder, not in `mods`.
2. **Otherwise the author can send the `Claude Chat` mod folder.** Copy it into `mods\`, with Skyrim closed.
3. **Last resort: build it.**
   - Run `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-plugin.ps1 -Test`, then `scripts/package.ps1`, then copy `dist\Claude Chat` into `mods\`.
   - This needs Visual Studio 2022 Build Tools with the C++ workload.
   - The first build compiles CommonLibSSE-NG through vcpkg and takes a long time.
   - Keep the repo in a short path; a long one breaks that build.

Then ask the user to refresh MO2 (F5) and enable `Claude Chat`.

**The hotkey is Shift+F10.**
- To change it, edit `ClaudeChat.ini` (`Key` is a DirectInput scan code, plus a `Modifier`).
- In this list, F8 (PGLite) and Shift+Enter (Community Shaders' Effects 11 editor) are taken. Plain F10 is Community Shaders' performance overlay; the chat is built to stay clear of it.

It's a personal dev tool, so disable `Claude Chat` before any Wabbajack compile.

## 5. Test without the game

Skyrim must be closed. The fake game uses devbench's port, 8920.

1. **Terminal 1**, in the repo: `node scripts/fake-game.mjs`
2. **Terminal 2**, in the repo: `scripts\chat-session.ps1 -ProjectDir <the folder from step 1>`
   - Claude Code shows a warning about development channels. You (not Claude) must accept it.
   - It may also print `server:gamechat · no MCP server configured with that name`. That's expected and harmless.
3. **Terminal 1** should print `[session] connected`, then `[status] channel not confirmed`, then `[status] ready`.
   - If `ready` never comes, the channel doesn't work with this Claude Code version, and the rest won't either.
4. **Type `hello` in terminal 1.** Right: `[ack] 1`, then `[status] Claude is working`, then `[assistant] ...` with a reply.

Stop the fake game (Ctrl+C) before starting Skyrim.

## 6. In the game

1. Start the session first: `scripts\chat-session.ps1 -ProjectDir <folder>`.
2. Launch the game from MO2, then load a save.
3. Press **Shift+F10**. The window opens ready to type, and the status climbs to `ready` within a few seconds.
4. Type `hello` and press **Enter**. The window goes to watching (see-through, and the game has the keys), and Claude's reply appears in it.
5. **Shift+F10** switches between watching and typing. **Escape** (while typing) closes the window.

The README's "Use" section has the full behaviour.

## If something's wrong

The plugin's log is `ClaudeChat.log` in the SKSE log folder (step 2), next to `skse64.log`.

| What you see | What it means |
|---|---|
| No window on Shift+F10 | Check `skse64.log` for `ClaudeChat.dll`, and `ClaudeChat.log` for a `Not active: ... not found` line (devbench or SKSE Menu Framework missing) or `lacks export(s)` (an old SKSE Menu Framework). |
| `Failed to dispatch message to devbench` once at startup | Harmless. devbench answers on the retry, and the next line should say the tool was registered. |
| Status `no session connected` | The chat session isn't running, or the server can't find the game. Start `chat-session.ps1` and check its terminal. |
| Status stuck at `channel not confirmed` | Wait a minute; the server re-sends its handshake. Or tell the session: `call the gamechat ready tool`. |
| `may need approval in the terminal: <tool>` | Claude is waiting for a permission answer in the terminal. Answer it there. |
| The window opens in an odd place or size | Its position and size are saved per machine in `ClaudeChat.window.ini`, next to `ClaudeChat.log`. Delete that file (with the game closed) to centre it again. |
| Another key does something odd with the window open | Another mod uses the same key. Change the hotkey in `ClaudeChat.ini`. |

## Know before you use it

- **Treat other plugins as trusted.** Any SKSE plugin in the game could post a message into the chat, and Claude treats it as your own words. Only run plugins you trust while a session is open. Permission prompts are always answered in the terminal, never from the game.
- **Expect rough edges.** The chat has been tested on one PC only, and watch mode is new.
