# ingame-claude-chat

A chat window inside Skyrim SE for talking to a running Claude Code session.

You type in the window in the game. The text goes to Claude Code as if you had typed it in the terminal. Claude's replies come back to the window. You can stay in the game while Claude works.

Setting it up on another PC: see [SETUP.md](SETUP.md).

## How it fits together

- `server/` is a small MCP server named `gamechat`. Claude Code loads it as a development channel. It asks the game for new messages every 2 seconds and passes them to Claude. It sends Claude's replies and its status back.
- The game side talks through devbench, a REST server that runs inside the game. The server only talks to devbench on 127.0.0.1, ports 8920 to 8929.
- `plugin/` is the SKSE plugin that draws the window. See "Game plugin" below.
- `scripts/` holds the launcher and a fake game for testing.

## Prerequisites

- Node 22 or newer.
- Claude Code. Channels are a research preview. Starting a session with `--dangerously-load-development-channels` shows a warning. You must accept it yourself in the terminal.
- For the game side only: devbench (Nexus mod 181326) and SKSE Menu Framework (Nexus mod 120352).

Install the server's packages once:

    cd server
    npm install

## Start a chat session

    scripts\chat-session.ps1

This sets `GAMECHAT_ACTIVE=1` for the session (restoring the previous value when it ends), then runs, from `c:\repos\imightbemeteor\ns3-pbr-dev`:

    claude --mcp-config <this repo>\scripts\gamechat.mcp.json --dangerously-load-development-channels server:gamechat

Options:

- `-Resume` adds `--resume`. `-Continue` adds `--continue`.
- `-ProjectDir <path>` runs it from another folder.
- `-WhatIf` prints what it would set and run, and does nothing.

`--resume` works. The server starts while the session picker is still open and its first handshakes go nowhere, so the status stays `channel not confirmed` for up to a minute after you pick a session; the server re-sends the handshake every 15 s five times, then every 60 s until Claude answers. To skip the wait, tell the session `call the gamechat ready tool`.

`scripts/gamechat.mcp.json` holds the absolute path to `server/src/index.js` (`C:/repos/imightbemeteor/ingame-claude-chat/server/src/index.js`). If you move the repo, edit that path. The launcher stops with a message if the file is missing.

### Fallback: register in the project

If you cannot use `--mcp-config`, add this to the project's `.mcp.json`:

    "gamechat": {
      "command": "node",
      "args": ["C:/repos/imightbemeteor/ingame-claude-chat/server/src/index.js"],
      "env": { "GAMECHAT_ACTIVE": "${GAMECHAT_ACTIVE:-0}" }
    }

Claude Code fills in `${GAMECHAT_ACTIVE:-0}` from its own environment, so the server is inert (no tools, no contact with the game) unless the session was started by `chat-session.ps1`, which sets `GAMECHAT_ACTIVE=1`. Do not put a plain `"1"` there: every ordinary session in the project would then start an active server, and one of them could take the game's chat over from the real chat session. You still need the `--dangerously-load-development-channels server:gamechat` flag, which the script passes.

## Smoke test without the game

Close Skyrim first. The fake game uses the same port as the real devbench (8920) and refuses to start if it is taken.

1. Terminal 1, from this folder: `node scripts/fake-game.mjs`
2. Terminal 2: `scripts\chat-session.ps1`. Accept the warning.
3. Terminal 1 should print `[session] connected`, then `[status] channel not confirmed`, then `[status] ready`.
4. Type a line in terminal 1, such as `hello`. Expect `[status] Claude is working` and `[ack] 1` (either order), and after a moment `[assistant] ...` with Claude's reply, then `[status] ready`.

On startup Claude Code warns `server:gamechat · no MCP server configured with that name`. Ignore it: the server comes from `--mcp-config`, which the warning does not count, and the channel works. Restarting the fake game (or the game) makes the server send a fresh handshake, which the session answers on its own. Lines typed in terminal 2 stay in the terminal; only channel messages are answered with the reply tool. The session is told not to write to the instance while Skyrim is running.

The server also tells the session whether the game is running, as a `kind="game"` channel event with `state` `running` or `stopped`, sent when the state changes and only once the handshake is done. `running` is sent when devbench answers, and again, saying it restarted, when the game's pid changes. `stopped` is sent after devbench has not answered for 10 seconds, so a hitch does not flap it; a crash or a hang counts too. On `stopped` the session checks that `SkyrimSE.exe` and `skse64_loader.exe` are gone, then carries on with work that was waiting for the game to close, so you need not tell it you quit. The session does not answer these events in the game. The fake game counts as the game, so it sends `running` too.

To try the answer buttons, ask Claude in the session to offer choices (the `reply` tool's optional `options`: 2 to 6 non-blank strings, each at most 80 characters). The fake game prints them as `[options] 1) ... | 2) ...`. Type `/choose N` in terminal 1 to click the Nth option of the last reply: it sends that text as a message with `choice: true`, which reaches Claude as `choice="true"`.

The fake game prints a status only when it changes. It prints `[no session] no heartbeat for 10 s` if the server goes quiet. Press Ctrl+C to stop it.

## Status banner

The window shows the session status as a banner above the prompt box, only when the status is not `ready` and not `Claude is working`. `ready` shows nothing. `Claude is working` is shown by the working line at the end of the history, so it has no banner.

| Status | Meaning | Banner |
| --- | --- | --- |
| `no session connected` | The plugin has had no heartbeat from an accepted server for 10 seconds. | shown |
| `channel not confirmed` | The server is up, but Claude has not answered the handshake yet. | shown |
| `ready` | The handshake is done and nothing is pending. | hidden |
| `Claude is working` | A message went to the session and no reply has come since, or only progress replies (`done: false`). | hidden (the working line shows it) |
| `may need approval in the terminal: <tool>` | A permission prompt appeared; it may still be waiting. Answer it in the terminal. Claude Code does not say when a prompt is answered, so this stays until Claude's next reply or your next message. | shown |
| `no reply yet; check the terminal` | Claude has been working for 5 minutes with no reply. | shown |

Each message you send also shows its own state: "sending", then "sent to session". If there is no acknowledgement within 15 seconds it shows "not delivered".

## Game plugin

`plugin/` is the SKSE plugin `ClaudeChat.dll`. It draws the chat window and talks to the server through devbench. The panel look (below) has not been tested in the game yet. The checks to do are listed in the modlist workspace's `docs/in-game-checks.md`.

### What it needs

- Skyrim SE 1.6.1170 with SKSE and Address Library.
- devbench (Nexus mod 181326).
- SKSE Menu Framework 3.x (Nexus mod 120352).

If devbench or the framework is missing, the plugin logs one "Not active" line and does nothing.

### Build

    powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-plugin.ps1 -Test

This needs Visual Studio 2022 Build Tools with the C++ workload. The first build is long, because it builds CommonLibSSE-NG through vcpkg. A long checkout path breaks that build. Keep the repo in a short path, or map one with `subst`. The result is `plugin/build/release/ClaudeChat.dll`.

### Package

    powershell -NoProfile -ExecutionPolicy Bypass -File scripts/package.ps1

This copies the DLL, `ClaudeChat.ini` and the `Fonts` folder into `dist/Claude Chat/SKSE/Plugins/` and prints each file's size and SHA256 (9 files: the DLL, the INI, five TTFs, the heading face's JSON and the OFL licence). It does not build. Build first.

### Install

1. Close Skyrim.
2. Copy `dist/Claude Chat` into the MO2 instance's `mods` folder.
3. Refresh MO2 and enable the mod.

It is a personal dev tool. Disable it before a Wabbajack compile. The plugin writes `ClaudeChat.log` to the SKSE log folder, with a `Mode: <from> -> <to> (<reason>)` line for each switch, a `Pause and blur cancelled (...)` or `Pause and blur not cancelled: ...` line when typing starts, and a `Typing ended; gave back blur: yes/no, pause: yes/no` line when it ends. A `HUD callback skipped` warning (logged once) means the framework rendered the window on a frame without the HUD callback, so the pause and blur may drift out of balance.

### Use

The window looks like the Claude Code panel in VS Code (dark theme): your messages in rounded boxes with the time above them, Claude's replies down a timeline of dots, the prompt box at the bottom. The window background stays partly see-through (full when typing, 50% when watching).

- The window has three modes: closed, typing and watching. Shift+F10 moves between them. Closed: it opens the window for typing. Typing: it switches to watching, on the key-up. Watching: it switches back to typing.
- The prompt box is rounded, with a Claude-orange border while typing. When it is empty it shows a placeholder: "Enter sends, Ctrl+Enter adds a line, Shift+F10 watches" while typing, "Shift+F10 to type" while watching. Its toolbar, inside the bottom edge, has a chip naming the mode (`typing` or `watching`) and, on the right, the send button (an orange square with an up arrow; greyed out when the box is empty or while watching).
- Typing: type in the box. Enter sends. Ctrl+Enter adds a line (at the end of the text). Holding Enter sends once. Not Shift+Enter: Community Shaders' Effects 11 editor and ENB open on it, and CS then swallowed Enter's key-up, so the window sent blank returns until it was closed. An empty Enter sends nothing and stays in typing. The send button does the same as Enter.
- Long lines wrap in the box at word boundaries. ImGui 1.90.8 has no word wrap in its multi-line box, so the window puts a line break in place of a space (a soft break) and takes it back when the text is sent: Claude gets the text as typed. A word wider than the box is not broken. Undo is off in the box (`ImGuiInputTextFlags_NoUndoRedo`): ImGui 1.90.8 records each re-flow as an undo step, so Ctrl+Z would stick. Ctrl+Z does nothing.
- Watching: the background drops to 50%, and the window keeps its size and layout: the box (with any draft in it) and the send button stay where they are, greyed out, there is no X, and the placeholder reads "Shift+F10 to type". The window takes no input. The game runs and has the keys, so you can play with the conversation visible.
- Sending (Enter, the send button, an answer button, a gamepad validate or Resend) goes back to watching.
- There are no Send and Close buttons. Escape or the title bar's X closes the window, from typing only. A draft you have typed is kept, through a close or a switch to watching, and typing picks up at its end. Escape while watching goes to the game, which opens its pause menu.
- Typing pauses the game (SKSE Menu Framework's Freeze Time, when that setting is on) but never blurs it; sending goes to watching, and the game runs again. The plugin undoes only the blur the framework puts on for its windows, and gives it back when typing ends. `kCancelPause` in `Window.cpp` (off) also undoes the pause, so the world keeps moving while you type; that passed in game on 2026-11-29 and was then turned off by preference. If the F1 menu locked first, the game stays paused and blurred while the chat types. If F1 opens while the chat types, the game is already paused, and F1's blur comes back when typing stops. If the framework's Freeze Time or Blur Background setting is off, nothing is left stuck.
- While typing, the keyboard goes to the window and not to the game. The window does nothing if the console, or a game text box, has the keyboard.
- Claude's replies are rendered as Markdown: headings, bold, italic, strikethrough, inline code, fenced code blocks (one colour, long lines clipped), nested bulleted and numbered lists, block quotes, rules and tables. Links show their text in link blue and are not clickable. Each reply is parsed once, when it arrives; if parsing fails the reply shows as plain text. Your own messages stay plain.
- Answer buttons: when Claude's `reply` carries `options`, they appear as buttons under that reply while it is the last thing in the history. A click sends the option's text as your message, marks it chosen and disables the rest; that reply keeps its buttons, the chosen one marked, as a record. Sending anything else instead removes them: a reply nobody clicked shows no buttons once anything follows it, so only the latest reply's unanswered buttons show. A blank option (only spaces) is refused by the server and, if one gets through, sends nothing. While watching they are greyed out; Shift+F10 to type, then click.
- Fonts: the mod ships IBM Plex Sans (Regular, SemiBold, Italic) and IBM Plex Mono Regular in `SKSE/Plugins/Fonts`, with the SIL OFL 1.1 licence (`IBM-Plex-OFL.txt`) beside them, and a copy of Plex Sans SemiBold as `ClaudeChat-Heading` (40 px, set by its JSON) for headings. SKSE Menu Framework loads them at startup. A face that fails to load falls back (bold and headings to a brighter colour, italic to a dimmer one, prose to the game font). The log has a `Font <stem>: loaded` line per face when the window first opens.
- The fonts have Latin-1 characters only, so typographic characters are mapped to plain stand-ins before parsing: em and en dashes to `-`, curly quotes to straight, `…` to `...`, arrows to `->` and `<-`, a check mark to `[x]`, bullets to `*`. Any other character outside Latin-1 shows as `?`.
- While the status is `Claude is working`, the last line of the history shows a Claude-orange star, a verb and the seconds so far: Skyrim verbs ("Consulting the Greybeards...", "Haggling with Belethor...") and a few of Claude Code's own, shuffled each turn and changed every 6 seconds. The session sends `done: false` on a progress reply, so the status (and the line) stays until the reply that ends the turn. Other statuses show in the status banner (see above).
- If a reply arrives while the window is closed, a HUD notice says "Claude replied".
- The window opens where you last left it, at the same size: its position and size are saved, once a move or resize settles, to `ClaudeChat.window.ini` in the SKSE log folder (next to `ClaudeChat.log`, outside the game's Data folder). If the screen is smaller than when it was saved, the window is fitted onto it. Delete the file to centre the window again.
- A message with no acknowledgement after 15 seconds shows "not delivered", with a Resend button.
- Start the Claude Code session with `scripts\chat-session.ps1` first. Without it the status reads `no session connected`.
- When you point at something ("this", "that one"), the session reads the console selection through devbench `inspect` (`kind: refs, selected: true`). The window does not show or send it.

To change the hotkey, edit `SKSE/Plugins/ClaudeChat.ini` and restart the game. `Key` is a DirectInput scan code (0x44 is F10) and `Modifier` is `none`, `shift`, `ctrl` or `alt`. A missing file or a bad value gives Shift+F10. It is not Shift+F8 because PGLite opens on F8 whether or not Shift is held, so both menus opened and PGLite took some of the input (found 2026-11-28). From closed or watching, any key works, on its key-down. Only the switch from typing to watching needs an F-key, Pause or Scroll Lock, and it happens on the key-up. With any other key, sending goes back to watching, and Escape or the title bar's X closes from typing.

### Tested

- 2026-12-01, the panel look (Markdown, fonts, banner, prompt box, soft wrap, answer buttons): built and unit-tested (118 C++ tests, 66 server tests); not yet tested in game.
- 2026-11-29, watch mode: built and unit-tested (52 tests); not yet tested in game.
- 2026-11-28, smoke test without the game, Claude Code 2.1.318: passed. Handshake to `[status] ready`, a message in and Claude's reply out, and a fake-game restart reconnected with a fresh handshake. `-Resume`: messages both ways work once the channel is confirmed, but all five handshakes were sent while the picker was open, so it stayed `channel not confirmed` until `ready` was called by hand. Fixed: the handshake is now re-sent every 60 s after the first five (not yet re-run with `-Resume`).
- 2026-11-28, in the game (NS3 PBR, 1.6.1170, SKSE Menu Framework 3.23.0, devbench 1.39.0): loads; the window and its controls work; status reaches `ready`; a message reaches the session and the reply shows in the window. Key clashes found and fixed on the way: Shift+F8 also opened PGLite (now Shift+F10); Shift+Enter opened Community Shaders' Effects 11 editor and left Enter stuck (now Ctrl+Enter adds a line and a held Enter sends once); closing with Shift+F10 turned on CS's F10 performance overlay (now closes on key-up). All three fixes rechecked in game. A reply with the window closed shows the `Claude replied` notice, and restarting the game with the session kept running delivers and answers the first new message. The rest of the checks are in the modlist workspace's `docs/in-game-checks.md`.

## Security

Nothing listens on the network. The server opens no port. The only way in is devbench's event bus inside the game.

Any SKSE plugin loaded in the game could emit a `claudechat.message` event. The channel treats such a message as your own words, so Claude may act on it. Only run plugins you trust while a chat session is open. The server never answers permission prompts for you; approvals stay in the terminal.

## Tests

    cd server
    npm test
