# ingame-claude-chat

A chat window inside Skyrim SE for talking to a running Claude Code session.

You type in the window in the game. The text goes to Claude Code as if you had typed it in the terminal. Claude's replies come back to the window. You can stay in the game while Claude works.

## How it fits together

- `server/` is a small MCP server named `gamechat`. Claude Code loads it as a development channel. It asks the game for new messages every 2 seconds and passes them to Claude. It sends Claude's replies and a status line back.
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

This runs, from `c:\repos\imightbemeteor\ns3-pbr-dev`:

    claude --mcp-config <this repo>\scripts\gamechat.mcp.json --dangerously-load-development-channels server:gamechat

Options:

- `-Resume` adds `--resume`. `-Continue` adds `--continue`.
- `-ProjectDir <path>` runs it from another folder.
- `-WhatIf` prints the command and runs nothing.

If `--resume` does not deliver messages, start a fresh session instead.

`scripts/gamechat.mcp.json` holds the absolute path to `server/src/index.js` (`C:/repos/imightbemeteor/ingame-claude-chat/server/src/index.js`). If you move the repo, edit that path. The launcher stops with a message if the file is missing.

### Fallback: register in the project

If you cannot use `--mcp-config`, add this to the project's `.mcp.json`:

    "gamechat": {
      "command": "node",
      "args": ["C:/repos/imightbemeteor/ingame-claude-chat/server/src/index.js"]
    }

Without `GAMECHAT_ACTIVE=1` the server is inert: it offers no tools and does not talk to the game. Set `"env": { "GAMECHAT_ACTIVE": "1" }` for the sessions that should chat. You still need the `--dangerously-load-development-channels server:gamechat` flag.

## Smoke test without the game

Close Skyrim first. The fake game uses the same port as the real devbench (8920) and refuses to start if it is taken.

1. Terminal 1, from this folder: `node scripts/fake-game.mjs`
2. Terminal 2: `scripts\chat-session.ps1`. Accept the warning.
3. Terminal 1 should print `[session] connected`, then `[status] channel not confirmed`, then `[status] ready`.
4. Type a line in terminal 1, such as `hello`. Expect `[ack] 1`, and after a moment `[assistant] ...` with Claude's reply.

The fake game prints a status only when it changes. It prints `[no session] no heartbeat for 10 s` if the server goes quiet. Close stdin (Ctrl+Z, Enter on Windows) to stop it.

## Status line

The window shows one status line for the session.

| Status | Meaning |
| --- | --- |
| `no session connected` | The plugin has had no heartbeat from an accepted server for 10 seconds. |
| `channel not confirmed` | The server is up, but Claude has not answered the handshake yet. |
| `ready` | The handshake is done and nothing is pending. |
| `Claude is working` | A message went to the session and no reply has come since. |
| `needs approval in the terminal: <tool>` | A permission prompt is waiting. Answer it in the terminal. |
| `no reply yet; check the terminal` | Claude has been working for 5 minutes with no reply. |

Each message you send also shows its own state: "sending", then "sent to session". If there is no acknowledgement within 15 seconds it shows "not delivered".

## Game plugin

Not built yet. The window will open with Shift+F8.

## Security

Nothing listens on the network. The server opens no port. The only way in is devbench's event bus inside the game.

Any SKSE plugin loaded in the game could emit a `claudechat.message` event. The channel treats such a message as your own words, so Claude may act on it. Only run plugins you trust while a chat session is open. The server never answers permission prompts for you; approvals stay in the terminal.

## Tests

    cd server
    npm test
