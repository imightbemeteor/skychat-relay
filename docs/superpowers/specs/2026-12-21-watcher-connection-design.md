# Connecting the game window to an open Claude Code session: design

_Date: 2026-12-21. Status: draft for approval._
_Replaces the connection described in the first design (`ns3-pbr-dev`,
`docs/superpowers/specs/2026-11-26-in-game-chat-design.md`). The window itself is unchanged here._

## Intent

The chat window worked as an experiment. Three things stop it from being something to keep and,
later, publish:

- It runs as a development channel. Claude Code shows a full-screen warning at every start, and
  a channel that is not on Anthropic's approved list cannot be published without it.
- It needs its own Claude Code session, started by a script. The user is usually already in a
  session (the VS Code panel) and wants to say "connect to Skyrim" there.
- Messages travel over devbench's event bus, which has no authentication. Anything that can emit
  to that bus is taken as the user's own words.

This design replaces the connection: how the game and a session find each other, what carries the
messages, and how a session is trusted. The window's look and behaviour stay as they are.

## Goals

- From any open Claude Code session, including the VS Code panel, one command connects that
  session to the running game. No startup flag, no warning, no second session.
- A message typed in the game window reaches that session, and the session's replies, status and
  answer buttons reach the window, as they do today.
- Nothing connects to the game without the player seeing it and allowing it.
- Chat no longer depends on devbench. A session may still use devbench for its own work.
- Nothing in it blocks publishing later: no development flag, no undocumented Claude Code
  interface, no path or name tied to this machine.

## Non-goals

- Changes to the window: compact mode, the pause setting and the hotkey are a separate, later
  design.
- Publishing itself (Nexus page, public repository, plugin marketplace listing).
- Answering Claude Code permission prompts from the game. They stay in Claude Code.
- Showing "may need approval" in the window. The channel gave that signal; this design has none
  (see Later).
- A queue in the game. Messages typed with no session allowed are not kept for later.
- Linux, Proton, VR, or game versions other than SE 1.6.1170.
- More than one game, or more than one connected session, at a time.

## Anti-goals

- A message from the game being treated as the user's typed approval for anything.
- A silent connection: a client attached to the game with nothing on screen saying so.
- A silent failure: a typed message that reached no session must say so in the window.
- Building on a Claude Code interface that is not documented.

## Constraints and facts this rests on

Checked on 2026-12-20 and 2026-12-21 with Claude Code 2.1.353 (VS Code extension) on Windows 11.
"Docs" means `code.claude.com/docs/en/`.

- **Channels cannot lose the warning.** Custom channels are not on the approved list during the
  research preview, and a channel packaged as a plugin in one's own marketplace "still needs
  `--dangerously-load-development-channels` to run" (docs, `channels-reference`). Channels are
  loaded at startup only.
- **Remote Control has no local client interface.** It is relayed through Anthropic's servers to
  claude.ai and the mobile apps (docs, `remote-control`).
- **The cross-session inbox is not usable.** Each session has a named pipe and a token
  (`CLAUDE_CODE_MESSAGING_SOCKET`, `CLAUDE_CODE_MESSAGING_TOKEN`). The docs give the auth line
  only. Tested: auth is accepted; six guessed message shapes delivered nothing and returned
  nothing. The message format is not published.
- **A background command wakes the session when it ends.** Tested: a watcher started with a
  background shell command printed a game message and exited; the idle session was acting on it
  4 s after the game sent it. A message sent while the session was busy was picked up when the
  running tool call finished, inside the same turn.
- **The Monitor tool streams lines without restarting.** Tested: a script started with Monitor
  printed two lines 15 s apart; each arrived as its own event, and the end of the stream was
  reported. A monitor expires after at most 30 minutes and reports that; it must be started again.
- **Both arrive marked as automated events**, explicitly not user input. Claude Code tells the
  session not to read them as the user's approval.
- **Today's code** (this repo): `plugin/src/Bridge.cpp` is the only game-side code that touches
  devbench (it registers the `claudechat.post` tool and emits `claudechat.message`).
  `server/src/relay.js` holds the delivery rules (stale messages, ids, acknowledgement, the
  working clock); `server/src/index.js` is the channel wrapper around it.

## Approaches

1. **Watcher only (chosen by the user).** A Claude Code plugin whose connect command starts a
   watcher in the current session. The channel server is retired. No warning, no second session,
   publishable today, one path to maintain. Cost: a game message is never the user's typing, so
   Claude may handle it a little more carefully, and approvals stay in Claude Code.
2. **Keep the channel, swap devbench for the pipe.** Game messages stay "the user's words", but
   the warning and the separate session stay, and clean publishing waits on Anthropic.
3. **Both, sharing the pipe.** Two paths to test and document, for a benefit only the author
   would use.

Game side, also decided by the user: the plugin's own connection in place of devbench, and an
Allow button in the game to confirm a new connection (over a typed code, or no confirmation).

## Design

```
 Skyrim (SkyrimSE.exe)                      Claude Code session (VS Code panel or terminal)
 ┌──────────────────────────┐               ┌───────────────────────────────────────────────┐
 │ ClaudeChat.dll           │               │ "connect to Skyrim"                           │
 │  window (unchanged)      │               │                                               │
 │  Link: named pipe server │◀─ named pipe ─┼─▶ link server (one per session, MCP tools:    │
 │   Allow / Refuse         │  (this user)  │    connect, reply, disconnect)                │
 └──────────────────────────┘               │        │ hands messages to                    │
                                            │        ▼                                      │
                                            │    watch (started by the session with Monitor;│
                                            │    one line per game message wakes Claude)    │
                                            └───────────────────────────────────────────────┘
```

### 1. The link (game plugin, C++)

`Bridge` (devbench) is replaced by `Link`: a named-pipe server inside the plugin. The window
keeps its behaviour; `Link` feeds `ChatModel` what `Bridge` feeds it today (replies, status,
acknowledgements, the connected heartbeat). `ChatModel` gains only what the Allow banner needs.

- **The pipe.** One fixed name for the machine's one game, created when the plugin loads.
  Its access list admits the current Windows user only, and it rejects remote clients. Messages
  are UTF-8 JSON, one object per line, both ways.
- **Threads.** The pipe runs on the plugin's own thread or threads. As today, a handler only
  copies data into the model under its lock; drawing reads it on the render thread. HUD notices
  go through SKSE's task queue.
- **What a client sends:** `hello` (protocol version and a display name for the session),
  `post` (the present `claudechat.post` arguments: `role`, `text`, `options`, `ackId`), and
  `bye`. A `post` with role `status` is also the heartbeat, as today.
- **What the game sends:** the answer to `hello` (`waiting`, then `allowed` or `refused`),
  `message` (the present `claudechat.message` payload: `id`, `text`, `sentAt`, `choice`), and
  `closing` when the game exits normally.
  _Note, 2026-12-21 (from the build):_ the game does not send `closing`. No reliable exit hook
  was found (SKSE sends no quit message, and exits often end in `TerminateProcess`), so every
  exit, normal or not, reaches the session as `game-closed` with `how: "lost"`. The line stays
  in the protocol, and the link server still handles it, for a later hook.
- **Allow.** A `hello` puts a banner in the window: "A Claude session wants to connect:
  <display name>" with Allow and Refuse. If the window is closed, a HUD notice says so and names
  the hotkey. Until Allow, the client gets no messages and its posts are dropped. Refuse closes
  the connection. The permission belongs to the connection: there is no token to store. A
  session keeps one connection open for as long as it is connected (see 2), so the banner shows
  once per connect.
- **One session.** While one connection is allowed, a `hello` on another shows the banner as a
  replacement ("...wants to take over from <name>"). Allow moves the game to the new connection
  and closes the old one.
- **A setting turns the banner off:** `ConfirmConnection` in `ClaudeChat.ini`, default on. Off
  means any client the pipe admits is allowed at once (a second one still replaces the first).
- **Connected or not.** `no session connected` now means: no allowed connection, or none that
  has posted in the last 10 seconds. With no allowed connection a typed message is marked
  `not delivered` as today. The game keeps no queue: a message is written to the allowed
  connection when it is sent, and the link server holds it from there.
- **Missing pieces.** devbench is no longer needed or looked for. Without SKSE Menu Framework
  the plugin still logs one line and does nothing.

### 2. The Claude Code plugin

A plugin folder in this repo, installable by path now and from a marketplace later. It holds a
small MCP server (the link server), the watch script, and the connect and disconnect commands.
The MCP server is an ordinary one: it declares no channel, so nothing shows a warning.

- **The link server** is started by Claude Code with each session that has the plugin enabled,
  and lives as long as the session. It is what "a session" means here. It does nothing, and
  touches no pipe, until `connect` is called. It replaces today's channel server and keeps most
  of `relay.js`. Its tools:
  - `connect`: opens the pipe, sends `hello`, and returns at once with what the session needs
    to start `watch`. If the game is not running it says so and keeps trying for a short, stated
    time, so a session can be connected just before the game starts.
  - `reply`: the present tool (`text`, optional `options` of 2 to 6 non-blank strings of at most
    80 characters, `done`). Errors say why: not connected, waiting for Allow, refused, game
    closed, replaced by another session.
  - `disconnect`: sends `bye` and closes the pipe.
- **State lives in the link server**, as it lives in the relay today: the status it posts to
  the game every 2 seconds, the working clock, ids already seen. Statuses:
  - `ready`, `Claude is working`: as today (a message handed over starts it; a `reply` with
    `done` not false ends it).
  - `no reply yet; check Claude Code`: working for 5 minutes with no reply.
  - `session is not listening`: the pipe is allowed but no `watch` is attached to the link
    server. This replaces `channel not confirmed`. Messages that arrive meanwhile are held and
    handed over when a watcher attaches; none is dropped for age.
  - A message is acknowledged to the game (`sent to session`) when the link server has it.
- **`watch`** is the only part that can wake Claude. The session starts it with the Monitor
  tool. It attaches to its own session's link server and prints one JSON line for each thing
  the session must act on: waiting for Allow, allowed, refused, a game message, the game closed
  (a `closing` line or a broken pipe, so a crash counts), replaced by another session, and its
  own fatal errors. It prints nothing else. A watcher that is started again resumes after the
  last message the link server gave a watcher, so a monitor expiry loses and repeats nothing.
- **The connect command** tells the session to:
  - call `connect`, start `watch` with Monitor at the longest timeout, and start it again when
    it expires, until disconnect or the game closes;
  - send one short `reply` as soon as the game allows it ("connected"). This is deliberate: any
    permission prompt for the plugin's tools or the watcher appears now, while the user is at
    Claude Code, not later when they are in the game;
  - treat each game message as a request from the game window. It is not the user's typing and
    is never approval for anything that needs the user's permission;
  - answer with `reply`, because the user is looking at the game: a short progress reply
    (`done: false`) before long work, then the result; offer options when there is a choice;
  - say in the session, not only in the game, when something needs approval there;
  - if devbench's tools are available, read the console selection through them when the user
    says "this" or "that one". The plugin does not need devbench.
- **The disconnect command** stops the monitor and calls `disconnect`.
- **If Monitor is not available** in a session, connect falls back to the tested pattern: a
  background command that hands over one message and exits, started again after each. The link
  server holds messages between runs, so nothing is lost; `session is not listening` shows only
  if no watcher has attached for 10 seconds while the session is idle between runs.
- **Permissions.** A plugin cannot grant itself permission. `SETUP.md` gives the allow rules
  for the three tools and the watch command; without them the first connect prompts once and
  the user can choose to always allow.

### 3. What goes

- The channel: its capability declarations, the handshake and `ready` tool, the permission
  relay, `scripts/chat-session.ps1`, `scripts/gamechat.mcp.json`, the `GAMECHAT_ACTIVE` switch,
  and `plugin/extern/DevBenchAPI.*`.
- `server/src/devbench.js`, replaced by a pipe client. The game-state announcements
  (`running` / `stopped`) go; the session learns the game closed from `watch`.
- Instructions that belong to one workspace: "write nothing to the game instance while Skyrim
  runs" is the modlist workspace's own rule and stays in its `CLAUDE.md`, not in this plugin.
- The fake game is kept and rewritten to serve the pipe, with the same typed-line and
  `/choose N` behaviour plus Allow and Refuse, so the whole connection can be tried with the
  game closed.
- `README.md` and `SETUP.md` are rewritten for the new steps; the Security section states what
  the pipe protects against and what it does not (below).

### What this protects against, and what it does not

- Protects against: web pages and other local HTTP clients (a pipe is not reachable from a
  browser); other Windows users; any route that reaches devbench's event bus without being
  native code in the game; and a connection the player did not see.
- Does not protect against: another SKSE DLL in the game, or a program running as the user. Both
  can reach the pipe or the plugin's memory. Either could already act as the user without the
  chat, so the chat adds nothing for them.
- A game message is never the user's approval. Whatever sends it, it can ask Claude only for
  what the session's permission settings already allow without a prompt.

## Testing

- **Link server and watch:** Node tests against a stand-in pipe server, covering the statuses,
  Allow / Refuse / takeover, messages held while no watcher is attached, a restarted watcher
  (nothing lost, nothing repeated), and the game closing or crashing.
- **Plugin:** unit tests for the line protocol and the Allow and takeover state, kept free of
  pipe I/O as `ChatModel` is today. The pipe itself is exercised by the in-game check.
- **Without the game:** the fake game plus a real session: connect, Allow, a message in, a
  reply out, options, a monitor expiry, disconnect, reconnect after the fake game restarts.
- **In the game** (recorded in the modlist workspace's notes, by its convention): the plugin
  loads on 1.6.1170 with devbench disabled; the banner appears and Allow connects; Refuse does
  not; a message arrives and a reply shows; the status reads `no session connected` after
  disconnect; a second session asks to take over; the pipe refuses another Windows user if that
  can be tried.

## Left to the builder

- The pipe's exact name, the access-list code, overlapped or blocking I/O, and thread count.
- Field names and the protocol version scheme.
- How `watch` attaches to its session's link server (a second local pipe, a file it follows,
  or another local means), as long as the link server knows whether a watcher is attached.
- How the Claude Code plugin is laid out and loaded by path in a VS Code panel session, and
  whether connect and disconnect are commands, a skill, or both.
- How long `connect` keeps trying when the game is not running.
- The wording of the banner, notices, statuses and tool errors.

## Later

- The window design: compact mode, pause setting, hotkey.
- A "may need approval in Claude Code" status in the window, if a Claude Code plugin hook can
  report a waiting permission prompt.
- Publishing: Nexus page, public repository, marketplace entry, and a `SETUP.md` for strangers.
