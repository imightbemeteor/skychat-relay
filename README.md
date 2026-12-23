# SkyChat Relay

A chat window inside Skyrim SE for talking to an AI coding agent you already have open on the same PC. It works with Claude Code today, in the VS Code panel or in a terminal.

You type in the window in the game. The agent's session receives it as a request from the game window, and Claude's replies, its status and its answer buttons come back to the window. You can stay in the game while Claude works.

Setting it up on another PC: see [SETUP.md](SETUP.md).

## How it fits together

```text
 Skyrim (SkyrimSE.exe)                      Claude Code session (VS Code panel or terminal)
 ┌──────────────────────────┐               ┌───────────────────────────────────────────────┐
 │ SkyChat.dll              │               │ "connect to Skyrim"                           │
 │  chat window             │               │                                               │
 │  Link: named pipe server │◀─ named pipe ─┼─▶ link server (one per session, MCP tools:    │
 │   Allow / Refuse         │  (this user)  │    connect, reply, disconnect)                │
 └──────────────────────────┘               │        │ hands messages to                    │
                                            │        ▼                                      │
                                            │    watch (started by the session with Monitor;│
                                            │    one line per game message wakes Claude)    │
                                            └───────────────────────────────────────────────┘
```

- `plugin/` is the SKSE plugin `SkyChat.dll`. It draws the window and serves the named pipe `\\.\pipe\SkyChat.v1`. Only the current Windows user can open the pipe, and only from this PC. When a session connects, the window asks you to Allow or Refuse it. See "Game plugin" below.
- `claude-plugin/` is a Claude Code plugin named `skychat`. It holds:
  - the link server, an MCP server named `link`. Claude Code starts one with each session that has the plugin enabled, and it lives as long as the session. It does nothing, and touches no pipe, until its `connect` tool is called. Its tools are `connect`, `reply` and `disconnect`.
  - `server/src/watch.ts`, the watcher. The session runs it with Claude Code's Monitor tool. It prints one JSON line for each thing the session must act on (waiting for Allow, allowed, refused, a game message, the game closed, the game not found, the pipe not served by Skyrim, replaced by another session, disconnected by the player, an error) and nothing else. Each line wakes Claude.
  - the commands `connect` and `disconnect`, which tell the session what to do.
- `scripts/` holds the build, package, format and check scripts, and a fake game for trying the connection with Skyrim closed.

The game and the link server talk over the pipe in UTF-8 JSON, one object per line. The link server posts the session's status to the game every 2 seconds; that is also how the game knows a session is there.

## Prerequisites

- Node 22.18 or newer (it runs the link server's TypeScript directly; there is no build step).
- Claude Code, in the VS Code panel or a terminal. On Windows, Git Bash must be installed: Claude Code offers the Monitor tool there only when it is.
- For the game side only: SKSE Menu Framework 3.x (Nexus mod 120352). devbench is not needed.

Install the link server's packages once:

```powershell
cd claude-plugin/server
npm install
```

## Install the Claude Code plugin

The plugin is loaded from this repo's `claude-plugin` folder by its path. Use the absolute path of your checkout in place of `<path to this repo>`.

In a terminal session, start Claude Code with the `--plugin-dir` flag:

```powershell
claude --plugin-dir "<path to this repo>/claude-plugin"
```

In a VS Code panel session there is no command line to add a flag to. Set the environment variable `CLAUDE_CODE_PLUGIN_DIRS` to the same path instead, through the Claude Code extension's `claudeCode.environmentVariables` setting, then start a new conversation. A window reload may be needed before the setting takes effect. SETUP.md has the steps.

Check that it loaded: type `/mcp` in the session and look for `plugin:skychat:link`, and type `/` to find `/skychat:connect` and `/skychat:disconnect`.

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

## Connect and disconnect

1. Start the game, or the fake game (below). The order does not matter: if the game is not running yet, `connect` says so and keeps looking for it every 2 seconds for 60 seconds.
2. In the session, run `/skychat:connect`, or say "connect to Skyrim". The session calls `connect`, starts the watcher with Monitor at the longest timeout, and starts it again each time the monitor expires.
3. The chat window shows `A Claude session wants to connect: <name>` with Allow and Refuse. The name is the session's folder and the title of its Claude Code tab, such as `my-mod "Fix the quest marker"`, unless you ask for another name when you connect. A session without a title yet shows as `my-mod (Claude Code)`, and a renamed tab shows its new title the next time it connects. The window opens by itself, ready to type, which pauses the game; if it was open for watching, it switches to typing. It does not do so on the main menu or a loading screen, or while the console or another text box is in use. A HUD notice then says "A Claude session wants to connect (Shift+F10 opens the chat window)" if the window is closed. The buttons work while typing; while watching they are greyed out.
4. Click **Allow**. The session sends one short reply, "Connected to <name>", at once, with the same name as the banner. This is deliberate: any permission prompt for the plugin's tools or the watcher shows up now, while you are at Claude Code, and not later while you are in the game.

The Allow belongs to that connection. A session keeps one connection open for as long as it is connected, so you see the banner once per connect. **Refuse** closes the connection, and the session tells you so and stops watching.

Only one session is connected at a time. If another session connects while one is, the banner reads `<new name> wants to take over from <old name>`. Allow moves the game to the new session; the old one is told it was replaced and stops watching.

To disconnect, run `/skychat:disconnect`, or type `/disconnect` in the game. The session stops the watcher and closes the connection, and the window's title says `Disconnected` at once. Closing the session does the same. When the game closes, or crashes, the watcher reports it and the session stops watching.

Every session must be allowed in the window; no setting turns that off. The window opening by itself allows nothing.

### What the session does with a game message

The connect command tells the session:

- A game message is a request from the Skyrim chat window. It is not you typing in the session, and it is never approval for anything that needs your permission.
- Answer with `reply`, because you are looking at the game. Before long work, send a short progress reply first, then the result. Offer answer buttons when there is a choice to make.
- When something needs your approval in Claude Code, say so in the session as well as in the game.
- If the session also has devbench's tools, read the console selection through them when you say "this" or "that one". The plugin itself does not need devbench.

## Try it without the game

`scripts/fake-game.ts` stands in for Skyrim: it serves a pipe of its own, `\\.\pipe\SkyChat.fake`, prints what the session posts, and sends each line you type as a message from the chat window. A session uses the game's pipe only when Skyrim serves it, so the session must be pointed at the fake game: set the environment variable `SKYCHAT_PIPE` to `\\.\pipe\SkyChat.fake` where the session gets its environment (next to `CLAUDE_CODE_PLUGIN_DIRS`, see above), start a new session, and remove it again afterwards. With `SKYCHAT_PIPE` set, the session does not check which program serves the pipe.

1. In a terminal, from this folder: `node scripts/fake-game.ts`. It prints `[fake-game] pipe \\.\pipe\SkyChat.fake` and `[fake-game] listening`.
2. In a session with the plugin loaded, run `/skychat:connect`.
3. The fake game prints `[request] <name>` and `[fake-game] type /allow or /refuse`. Type `/allow`.
4. Expect `[fake-game] allowed` and `[session] connected`, then `[status] ready` and `[assistant] Connected to <name>`, in either order.
5. Type a line, such as `hello`. Expect `[status] Claude is working` and `[ack] 1`, then `[assistant] ...` with Claude's reply, then `[status] ready`.
6. Run `/skychat:disconnect` in the session. About 10 seconds later the fake game prints `[no session] no heartbeat for 10 s`.

To see that nothing is lost while the watcher is not running, ask the session to stop its monitor, then type a line in the fake game. It is acknowledged (`[ack] N`), and after 10 seconds the status turns to `session is not listening`. Ask the session to start the watcher again: the line is handed over and answered. A monitor that expires (after at most 30 minutes) is the same case, and the session starts it again on its own.

To try the answer buttons, ask Claude to offer choices (the `reply` tool's optional `options`: 2 to 6 non-blank strings, each at most 80 characters). The fake game prints them as `[options] 1) ... | 2) ...`. Type `/choose N` to click the Nth option of the last reply: it sends that text as a message marked as a choice.

Other things the fake game takes: `/refuse` refuses a waiting session, `/disconnect` ends the connection as the player can, and `node scripts/fake-game.ts --no-confirm` allows every session at once. That switch is for the fake game only; the game always waits for Allow. It prints a status only when it changes. Press Ctrl+C to stop it.

## Title and status banner

The window's title says who you are talking to: `SkyChat Relay | <name>`, with the name the Allow request showed, or `SkyChat Relay | Disconnected`. It says `Disconnected` when no session is allowed, or the allowed one has posted nothing for 10 seconds. A message you send then is marked "not delivered" at once.

While a session is connected, the window shows its status as a banner above the prompt box, only when the status is not `ready` and not `Claude is working`. `ready` shows nothing. `Claude is working` is shown by the working line at the end of the history, so it has no banner.

| Status | Meaning | Banner |
| --- | --- | --- |
| `ready` | A session is connected, allowed and watching, and nothing is pending. | hidden |
| `Claude is working` | A message was handed to the session and no reply has come since, or only progress replies (`done: false`). | hidden (the working line shows it) |
| `no reply yet; check Claude Code` | Claude has been working for 5 minutes with no reply. It may be waiting for an approval in Claude Code. | shown |
| `session is not listening` | The session is connected and allowed, but no watcher has been attached for 10 seconds: a monitor ended and has not been started again yet. Messages you send meanwhile are held by the session and handed over when a watcher attaches; none is dropped for age. Disconnecting, from either side, drops the ones still held, though the window goes on saying "sent to session". | shown |

Each message you send also shows its own state: "sending", then "sent to session" once the session's link server has it. If there is no acknowledgement within 15 seconds, or no session is connected when you send it, it shows "not delivered", and you can resend it. The game keeps no queue: a message sent while no session is allowed is not kept for later.

## Game plugin

`plugin/` is the SKSE plugin `SkyChat.dll`. It draws the chat window and serves the named pipe the session connects to. The window has been used in the game, but its panel look (below) has had no check of its own there. "Tested" below lists what passed and what has not been checked.

### What it needs

- Skyrim SE 1.6.1170, the only version tested, with SKSE and Address Library. The plugin is also built for 1.5.97, other 1.6 versions and 1.7 (up to 1.7.104).
- Skyrim VR: most likely not compatible, and the developers have no VR hardware to test with.
- SKSE Menu Framework 3.x (Nexus mod 120352).

If the framework is missing, the plugin logs one `Not active: SKSE Menu Framework not found` line and does nothing. If the pipe cannot be made, for example because another program holds the name, the window still opens, with `Disconnected` in its title, and `SkyChat.log` has a `Not active: ...` line saying why.

### Build

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-plugin.ps1 -Test
```

This needs Visual Studio 2022, any edition (Build Tools is enough), with the "Desktop development with C++" workload, including its CMake tools and vcpkg. A newer Visual Studio may be installed too; the script does not use it. The first build is long, because it builds CommonLibSSE-NG through vcpkg. A long checkout path breaks that build. Keep the repo in a short path, or map one with `subst`. The result is `plugin/build/release/SkyChat.dll`.

### Package

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/package.ps1
```

This copies the DLL, `SkyChat.ini` and the `Fonts` folder into `dist/SkyChat Relay/SKSE/Plugins/` and prints each file's size and SHA256 (9 files: the DLL, the INI, five TTFs, the heading face's JSON and the OFL licence). It also copies the licence files into the mod's `Docs/SkyChat Relay/`. It does not build. Build first.

To make a zip that MO2 can install, run this from the repo after packaging (delete an older zip first):

```powershell
& "$env:SystemRoot\System32\tar.exe" -a -c -f "dist\SkyChat Relay-0.5.0.zip" -C "dist\SkyChat Relay" SKSE Docs
```

### Install

1. Close Skyrim.
2. Copy `dist/SkyChat Relay` into the MO2 instance's `mods` folder, or install the zip through MO2 and name the mod `SkyChat Relay`. Replacing an installed copy resets `SkyChat.ini`, so note a changed hotkey first.
3. Refresh MO2 and enable the mod.

It is a personal dev tool. Disable it before a Wabbajack compile. The plugin writes `SkyChat.log` to the SKSE log folder. It logs the pipe it serves, each connection (`Pipe connection N connected`, the `hello` with the session's name, Allow or Refuse, and why it closed), a `Mode: <from> -> <to> (<reason>)` line for each switch of the window, a `Blur cancelled` or `Blur not cancelled: ...` line when typing starts, and a `Typing ended; gave back blur: yes/no` line when it ends. A `HUD callback skipped` warning (logged once) means the framework rendered the window on a frame without the HUD callback, so the blur may drift out of balance.

### Use

The window looks like the Claude Code panel in VS Code (dark theme): your messages in rounded boxes with the time above them, Claude's replies down a timeline of dots, the prompt box at the bottom. The window background stays partly see-through (full when typing, 50% when watching).

- The window has three modes: closed, typing and watching. Shift+F10 brings the chat up, or hides it if you are in it. Closed: it opens the window for typing. Typing: it closes the window, on the key-up. Watching: it switches back to typing.
- The prompt box is rounded, with a Claude-orange border while typing. When it is empty it shows a placeholder: "Enter sends, Shift+Enter adds a line, Esc returns to the game, /help lists the commands" while typing, "Shift+F10 to type" while watching. Its toolbar, inside the bottom edge, has a chip naming the mode (`typing` or `watching`) and, on the right, the send button (an orange square with an up arrow; greyed out when the box is empty or while watching).
- Typing: type in the box. Enter sends. Shift+Enter adds a line at the cursor; Ctrl+Enter adds one at the end of the text. Holding Enter sends once. Community Shaders' Effects 11 editor opens on Shift+Enter, but the key guard keeps typed keys from it. ENB also uses Shift+Enter and has not been tested with the chat: if its menu opens, use Ctrl+Enter. An empty Enter sends nothing and stays in typing. The send button does the same as Enter.
- Long lines wrap in the box at word boundaries. ImGui 1.90.8 has no word wrap in its multi-line box, so the window puts a line break in place of a space (a soft break) and takes it back when the text is sent: Claude gets the text as typed. A word wider than the box is not broken. Undo is off in the box (`ImGuiInputTextFlags_NoUndoRedo`): ImGui 1.90.8 records each re-flow as an undo step, so Ctrl+Z would stick. Ctrl+Z does nothing.
- Watching: the background drops to 50%, and the window keeps its size and layout: the box (with any draft in it) and the send button stay where they are, greyed out, there is no X, and the placeholder reads "Shift+F10 to type". The window takes no input. The game runs and has the keys, so you can play with the conversation visible.
- Sending (Enter, the send button, an answer button, a gamepad validate or Resend) stays in typing, so the next message can follow at once. The game stays paused for as long as you are typing, waiting for a reply included.
- Commands, typed as a message of their own, are for the window and are never sent to Claude. Case does not matter. Anything else, other slash commands included, is sent as a message.

  | Command | Short | Does |
  | --- | --- | --- |
  | `/close` | `/c` | closes the window |
  | `/return` | `/r` | switches to watching, as Escape does |
  | `/disconnect` | `/d` | ends the connection; the session is told and stops watching |
  | `/help` | `/?` | lists the keys and commands under the chat, until the next message |

- The chat starts with a welcome panel: how to connect (or, once connected, how to talk), and the same list of keys and commands. It scrolls away with the chat.
- Escape while typing switches to watching. It does not close the window. Escape while watching goes to the game, which opens its pause menu.
- There are no Send and Close buttons. The title bar's X closes the window, from typing only. A draft you have typed is kept, through a close or a switch to watching, and typing picks up at its end.
- Typing pauses the game (SKSE Menu Framework's Freeze Time, when that setting is on) but never blurs it; switching to watching (Escape) or closing the window lets the game run again. The plugin undoes only the blur the framework puts on for its windows, and gives it back when typing ends. If the F1 menu locked first, the game stays paused and blurred while the chat types. If F1 opens while the chat types, the game is already paused, and F1's blur comes back when typing stops. If the framework's Freeze Time or Blur Background setting is off, nothing is left stuck.
- While typing, the keyboard goes to the window and not to the game. Typed keys, mouse clicks and the mouse wheel are also kept from other mods that read the game's input directly, such as Wheeler. A Wheeler wheel that is already open stays on screen while you type, and its key does not close it until typing ends. The window does nothing if the console, or a game text box, has the keyboard.
- Claude's replies are rendered as Markdown: headings, bold, italic, strikethrough, inline code, fenced code blocks (one colour, long lines clipped), nested bulleted and numbered lists, block quotes, rules and tables. Links show their text in link blue and are not clickable. Each reply is parsed once, when it arrives; if parsing fails the reply shows as plain text. Your own messages stay plain.
- Answer buttons: when Claude's `reply` carries `options`, they appear as buttons under that reply while it is the last thing in the history. A click sends the option's text as your message, marks it chosen and disables the rest; that reply keeps its buttons, the chosen one marked, as a record. Sending anything else instead removes them: a reply nobody clicked shows no buttons once anything follows it, so only the latest reply's unanswered buttons show. A blank option (only spaces) is refused by the link server and, if one gets through, sends nothing. While watching they are greyed out; Shift+F10 to type, then click.
- Fonts: the mod ships IBM Plex Sans (Regular, SemiBold, Italic) and IBM Plex Mono Regular in `SKSE/Plugins/Fonts`, with the SIL OFL 1.1 licence (`IBM-Plex-OFL.txt`) beside them, and a copy of Plex Sans SemiBold as `SkyChat-Heading` (40 px, set by its JSON) for headings. SKSE Menu Framework loads them at startup. A face that fails to load falls back (bold and headings to a brighter colour, italic to a dimmer one, prose to the game font). The log has a `Font <stem>: loaded` line per face when the window first opens.
- The fonts have Latin-1 characters only, so typographic characters are mapped to plain stand-ins before parsing: em and en dashes to `-`, curly quotes to straight, `…` to `...`, arrows to `->` and `<-`, a check mark to `[x]`, bullets to `*`. Any other character outside Latin-1 shows as `?`.
- While the status is `Claude is working`, the last line of the history shows a Claude-orange star, a verb and the seconds so far: Skyrim verbs ("Consulting the Greybeards", "Stealing a sweetroll") and a few of Claude Code's own, shuffled each turn and changed every 6 seconds. The session sends `done: false` on a progress reply, so the status (and the line) stays until the reply that ends the turn. Other statuses show in the status banner (see above).
- If a reply arrives while the window is closed, a HUD notice says "Claude replied".
- When a session asks to connect, the Allow and Refuse banner shows above the prompt box (see "Connect and disconnect").
- The window opens where you last left it, at the same size: its position and size are saved, once a move or resize settles, to `SkyChat.window.ini` in the SKSE log folder (next to `SkyChat.log`, outside the game's Data folder). If the screen is smaller than when it was saved, the window is fitted onto it. Delete the file to centre the window again.
- **Ctrl+Up** and **Ctrl+Down** make the text larger or smaller while typing, in steps of 5%, from 50% to 200% of SKSE Menu Framework's font size. A faint hint in the prompt box's toolbar says so. Only the chat window changes. The size is saved with the window's position, as `FontPercent` in `SkyChat.window.ini`, where you can also type an exact value with the game closed. Well above 100% the letters get softer, because they are scaled up and not drawn again.
- A message with no acknowledgement after 15 seconds, or sent while no session is connected, shows "not delivered", with a Resend button.
- Connect a Claude Code session to chat (see "Connect and disconnect"). Without one the title says `Disconnected`.

To change the hotkey, edit `SKSE/Plugins/SkyChat.ini` and restart the game. `Key` is a DirectInput scan code (0x44 is F10) and `Modifier` is `none`, `shift`, `ctrl` or `alt`. A missing file or a bad value gives Shift+F10. It is not Shift+F8 because PGLite opens on F8 whether or not Shift is held, so both menus opened and PGLite took some of the input (found 2026-11-28). From closed or watching, any key works, on its key-down. Only hiding the window while typing needs an F-key, Pause or Scroll Lock, and it happens on the key-up. With any other key, `/close` and the title bar's X close it from typing.

To keep the window from opening when a session asks to connect, set `OpenOnConnect = false` under `[Window]` in the same file and restart the game. You then get the HUD notice instead. An older file without the setting counts as `true`.

### Tested

Entries from before 0.4.0 use the old names: Claude Chat Relay, ClaudeChat and skyrim-chat.

- 2026-12-23, in the game (NS3 PBR, 1.6.1170, SKSE 2.2.8): 0.5.0, the commands, the welcome and the hotkey. Passed: Shift+F10 opens the window, which stays open when the key is held and then let go, and hides it from typing; Escape and `/return` go to watching; `/close` closes; `/help` shows the list; `/disconnect` ends the connection, the session is told and stops watching, and it can connect again; "/return the sword" reaches the session as a message; the welcome. Not checked: sending a command with a gamepad, a hotkey that is not an F-key, and a second session taking over.
- 2026-12-22, in the game (NS3 PBR, 1.6.1170, SKSE 2.2.8): 0.4.1, the title bar. Passed: the title says `Disconnected`, then the session's name after Allow, and `Disconnected` again after a disconnect; no `no session connected` banner; a message sent while disconnected is "not delivered" at once, and Resend delivers it once a session is connected; answer buttons; Refuse, after which the session stops watching; quitting the game while connected, which the session notices by itself. Not checked: a second session taking over.
- 2026-12-22, in the game (CSVO, 1.6.1170, SKSE 2.2.6): the rename to SkyChat, 0.4.0. Passed: the renamed mod and Claude Code plugin found each other over `SkyChat.v1`; the banner and Allow; a typed message was answered; a heading, a list and answer buttons were shown, and a click came back as a choice; the heading font loaded under its new name; the window kept its place and text size from a copied `ClaudeChat.window.ini`; disconnect closed the connection. Not checked: Refuse, a second session taking over, closing the game while connected, and NS3 PBR.
- 2026-12-22, in the game (CSVO, 1.6.1170, SKSE Menu Framework 3.13, no Wheeler and no devbench): sending always stays in typing, a session always waits for Allow, and the session checks that Skyrim serves the pipe. Passed: the banner appeared and Allow connected the session; the box kept focus after sending with Enter and after clicking an answer button; Escape went to watching and the title bar's X closed the window; a new session, running the owner check, connected to the real game and replaced the first, which was told so. This is also the first run on SKSE Menu Framework 3.13. Not checked: focus after the send button and after Resend, the hint's text, an old `ClaudeChat.ini` with a `ConfirmConnection` line, `ClaudeChat.log` for the check's extra connection, and a `not-the-game` refusal against anything but the automated test's pipe.
- 2026-12-21, in the game, later the same day (NS3 PBR, 1.6.1170, Wheeler enabled, its wheel on G): the key guard and the `Keep typing` box. Passed: typing a message with a "g" no longer opens Wheeler, and the letter reaches the box; with the wheel opened first and the chat focused afterwards, an answer button can be clicked; with `Keep typing` ticked, sending keeps the box focused and Escape goes to watching without opening the game's pause menu; unticked, sending goes to watching and Escape closes, as before. G opens and closes Wheeler as usual once typing has ended (confirmed afterwards). Not confirmed: scrolling the history with the wheel open, the title bar's new text, the tick being remembered after a restart, and the user's messages and answer buttons going see-through while watching (changed after this check). Known limit: a wheel that is already open stays on screen while typing, and G does not close it until typing ends.
- 2026-12-21, in the game over the watcher connection (NS3 PBR, 1.6.1170, SKSE 2.2.8), with the plugin loaded through `CLAUDE_CODE_PLUGIN_DIRS` and no devbench in the chat path. Passed: `ClaudeChat.log` shows the pipe served and no devbench line, and `skse64.log` shows the DLL loaded correctly; connect shows the banner and Allow connects the session; a typed message is answered in the window and an answer button's click comes back as a choice; disconnect; Refuse (the session is told, and can ask again); three messages typed with no watcher running arrived in order, once each, when it was started again; a second session's takeover (the first is told it was replaced, and messages work afterwards); with `ConfirmConnection = false`, no banner and a HUD notice that a session connected; reconnecting after the game was restarted. The watch command as fixed after the try-out ran unchanged through Monitor each time. The game closing reached the session as `game-closed` with `how: "lost"` on normal quits, as designed: the game sends no `closing`. Not noted: how the HUD notice named the hotkey, the takeover banner's wording, and whether `no session connected` showed within 10 s of the disconnect. Not tried: `--once`, a reply with `done` false, the 30-minute monitor expiry, disconnect with the watcher still running, the allow rules, a client of another Windows user, and a second game instance. Found, and fixed later that day (see the entry above): with the Wheeler mod installed, pressing G while the chat window is typing opens Wheeler, and while Wheeler is open the window's answer buttons cannot be clicked. The window relies on SKSE Menu Framework to keep keys from the game, and Wheeler reads them another way.
- 2026-12-21, try-out in a VS Code panel session with `node scripts/fake-game.mjs` (Skyrim closed). The plugin loaded through the `claudeCode.environmentVariables` setting naming `CLAUDE_CODE_PLUGIN_DIRS`, in a new conversation (a window reload may be needed). `/skyrim-chat:connect` and `/skyrim-chat:disconnect` were available as slash commands, and the tool names `mcp__plugin_skyrim-chat_link__connect`, `__reply` and `__disconnect` were confirmed. Passed: connect and Allow (`[status] ready`, assistant replied "Connected."); a message answered (`Claude is working`, ack, reply, `ready`); watcher stopped, then `session is not listening` after about 10 s; watcher restarted, then the held message was answered; disconnect, then `[no session] no heartbeat for 10 s`. Not tried: `--once`, reply options, the refused, replaced and game-closed events, the 30-minute monitor expiry, the `.mcp.json` fallback and its `mcp__link__*` names, and anything in the real game. The try-out also found a fault: the watch command's quoted pipe path lost a backslash under Git Bash, which Monitor uses, so the watcher could not reach the link server. It was fixed afterwards (the command now has no backslash, and the pipe is given by name). The fix is covered by automated tests, including one that runs the command through Git Bash. The in-game check above then ran it in a live session.
- 2026-12-21, the connection described here (the named pipe with Allow and Refuse in the game, and the `skyrim-chat` Claude Code plugin in place of the earlier connection through devbench): the link server's 89 tests pass. See the two entries above for a real session and for the game.
- 2026-12-01, the panel look (Markdown, fonts, banner, prompt box, soft wrap, answer buttons): built and unit-tested (118 C++ tests, 66 server tests); not yet tested in game.
- 2026-11-29, watch mode: built and unit-tested (52 tests); not yet tested in game.
- 2026-11-28, smoke test without the game over the earlier connection, Claude Code 2.1.318: passed. The status reached `ready`, a message went in and Claude's reply came out, and a fake-game restart reconnected on its own. Resuming an earlier session also passed messages both ways, but its status needed a manual step before it reached `ready`; a fix was made then and never re-run before that connection was replaced.
- 2026-11-28, in the game over the earlier connection (NS3 PBR, 1.6.1170, SKSE Menu Framework 3.23.0, devbench 1.39.0): loads; the window and its controls work; status reaches `ready`; a message reaches the session and the reply shows in the window. Key clashes found and fixed on the way: Shift+F8 also opened PGLite (now Shift+F10); Shift+Enter opened Community Shaders' Effects 11 editor and left Enter stuck (now Ctrl+Enter adds a line and a held Enter sends once); closing with Shift+F10 turned on CS's F10 performance overlay (now closes on key-up). All three fixes rechecked in game. A reply with the window closed shows the `Claude replied` notice, and restarting the game with the session kept running delivers and answers the first new message. The rest of the checks are in the modlist workspace's `docs/in-game-checks.md`.

## Security

Nothing listens on the network. The game's pipe admits the current Windows user only, and it rejects clients on other machines.

What this protects against:

- Web pages and other local HTTP clients: a browser cannot reach a named pipe.
- Other Windows users on the PC.
- Anything that reaches devbench's event bus without being native code in the game: chat no longer goes through it.
- A connection you did not see: each session must be allowed in the window, and this cannot be turned off.
- A program that takes the pipe's name before the game starts and poses as the game: before a session sends anything, it asks Windows which program serves the pipe, and connects only if that is `SkyrimSE.exe` or `SkyrimVR.exe`, run by your own Windows user. Otherwise the session reports `not-the-game` and stops. The check goes by the program's file name, so it does not stop a program run by your own user that also names itself `SkyrimSE.exe`.

What it does not protect against:

- Another SKSE DLL in the game, or a program running as you. Both can reach the pipe or the plugin's memory. Either could already act as you without the chat, so the chat adds nothing for them.

A game message is never your approval. Whatever sends it, it can ask Claude only for what the session's permission settings already allow without a prompt.

## Tests

The link server and the watcher:

```powershell
cd claude-plugin/server
npm test
```

The game plugin's unit tests run with the build (`-Test`, above).

Before a release, run every check at once (about a minute once the plugin has been built):

```powershell
npm install   # once, in the repo's root: TypeScript, ESLint and Prettier
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/check.ps1
```

It exits 1 if any of these fails:

| | C++ | TypeScript | PowerShell |
| --- | --- | --- | --- |
| Formatting | clang-format (`plugin/.clang-format`) | Prettier (`.prettierrc.json`) | PSScriptAnalyzer (`PSScriptAnalyzerSettings.psd1`) |
| Linting | clang-tidy (`plugin/.clang-tidy`) and MSVC's `/analyze` | `tsc` (`tsconfig.json`) and ESLint (`eslint.config.js`) | PSScriptAnalyzer |
| Tests | Catch2, for everything that does not need the game | `node:test`, with a lower limit on coverage | none of their own |

It also runs `npm audit`, and fails if the version is not the same everywhere it is written. `scripts/format.ps1` formats everything, with 2-space indentation. The clang tools need the "C++ Clang tools for Windows" component of Visual Studio 2022; PSScriptAnalyzer is downloaded into `.tools/` the first time.

To change the version, give the new one to `scripts/set-version.ps1`. It edits all eight places, or none if they disagree, and does not build or commit:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/set-version.ps1 0.4.0
```

`git config blame.ignoreRevsFile .git-blame-ignore-revs` makes `git blame` skip the commit that only reformatted the code.

## Licence

GPL-3.0-or-later (`LICENSE`), with the additional permissions in `LICENSE-EXCEPTIONS.md`, which allow it to be linked with Skyrim. CommonLibSSE NG, which is built into the plugin, requires this. `THIRD-PARTY-NOTICES.txt` has the notices of the libraries in the DLL. Whoever gets the DLL must also be able to get the source it was built from.
