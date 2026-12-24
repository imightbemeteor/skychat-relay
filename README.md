# SkyChat Relay

Talk to Claude Code from a chat window inside Skyrim. You type in the game, Claude works on your PC, and the answers appear in the game.

[![Skyrim at night under green auroras, with the SkyChat window open. The player picked "Night with auroras" and Claude changed the weather.](docs/images/auroras.jpg)](https://www.youtube.com/watch?v=h7kCSP52qso)

[Watch the demo](https://www.youtube.com/watch?v=h7kCSP52qso) (37 seconds). Claude can change the game there because [DevBench](#better-with-devbench) is installed too.

## You need

- Skyrim SE. Only 1.6.1170 has been tested. The mod is also built for 1.5.97 and 1.7 (up to 1.7.104). VR most likely does not work.
- [SKSE](https://skse.silverlock.org/), [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444) and [SKSE Menu Framework](https://www.nexusmods.com/skyrimspecialedition/mods/120352) 3, each for your version of the game.
- [Claude Code](https://code.claude.com/docs/en/setup) 2.1.292 or newer, in a terminal or in VS Code.
- [Node.js](https://nodejs.org/) 22.18 or newer, and [Git for Windows](https://git-scm.com/downloads/win).

## Set up

**1. Install the mod.** Download **SkyChat Relay** from [Nexus Mods](https://www.nexusmods.com/skyrimspecialedition/mods/204861), install it with your mod manager and enable it. It is also on [GitHub](https://github.com/imightbemeteor/skychat-relay/releases/latest): take the **SkyChat Relay** zip there, not "Source code".

**2. Set up Claude Code.** Paste this into Claude Code:

```text
Download https://raw.githubusercontent.com/imightbemeteor/skychat-relay/main/SETUP.md with curl, read all of it, and set up SkyChat for me.
```

Or, if you have the `claude` command, run this in a terminal:

```text
claude plugin install skychat --marketplace imightbemeteor/skychat-relay
```

**3. Connect.** Load a save in Skyrim. Start a **new** Claude Code session and run `/skychat:connect`. Answer any permission prompts in Claude Code, then click **Allow** in the game. Claude Code may ask once more. Then say hello in the game.

## Better with DevBench

On its own, SkyChat is only a chat window: Claude cannot see or change the game. DevBench, a separate mod ([Nexus](https://www.nexusmods.com/skyrimspecialedition/mods/181326), [GitHub](https://github.com/alandtse/devbench)), gives Claude tools for that. Together they save time when you test mods or look into a problem, because you can ask from inside the game. For example:

- "Give me this armor and a greatsword, and equip them."
- "Spawn a few bandits and check their levels."
- "Did my patch remove the planks on this bridge?"

Install DevBench, then [connect it to Claude Code](https://github.com/alandtse/devbench#connect-an-mcp-client). Claude Code asks before it uses a new tool, and you answer there, not in the game, so allow the tools you want before you play.

With DevBench, Claude can run console commands and load, save or delete saves. Use a test character, or back up your saves first.

## How it works

```mermaid
flowchart LR
  You([You, in Skyrim]) <--> Window[Chat window<br/>SkyChat.dll]
  Window <-->|named pipe, this PC only| Link[Link server]
  Link <--> Claude[Your Claude Code session]
```

The mod draws the window. The plugin links it to the session you connected, and one session is connected at a time.

## Keys and commands

| In the game | Does |
| --- | --- |
| Shift+F10 | opens the window, or hides it while you type |
| Enter, Shift+Enter | sends, adds a line |
| Escape | back to the game, with the chat still visible |
| Ctrl+Up, Ctrl+Down | larger or smaller text |
| `/disconnect` | ends the connection |
| `/help` | lists the commands |

Typing pauses the game. To change the hotkey, or to stop the window opening when a session connects, edit `SKSE/Plugins/SkyChat.ini` in the mod and restart the game.

## Security

- Nothing listens on the network. Only your Windows user can reach the chat, and you allow each session in the game.
- A game message never counts as your approval. Claude Code's permission prompts are answered in Claude Code.
- Other SKSE plugins and programs running as you can reach the chat, so run only ones you trust.

[Security in full](docs/development.md#security-in-full)

## More

- [Troubleshooting and updating](docs/troubleshooting.md)
- [Building it and how it works inside](docs/development.md)
- [What has been tested](docs/test-log.md)

Licensed under [GPL-3.0-or-later](LICENSE), with [exceptions](LICENSE-EXCEPTIONS.md) that allow linking with Skyrim.
