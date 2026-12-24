# Development

How SkyChat Relay works, and how to run, build and release it. What has been tried in the game is in the [test log](test-log.md).

## How it works

```mermaid
flowchart LR
  subgraph Game[Skyrim, SkyChat.dll]
    Window[Chat window] <--> Pipe[Pipe server]
  end
  subgraph Session[Claude Code session]
    Server[Link server] -->|events| Watcher
    Watcher -->|a line wakes| Claude
    Claude -->|MCP tools| Server
  end
  Pipe <-->|named pipe| Server
```

- `plugin/` is the SKSE plugin `SkyChat.dll`. It draws the window with SKSE Menu Framework and serves the named pipe `\\.\pipe\SkyChat.v1`.
- `claude-plugin/` is the Claude Code plugin `skychat`:
  - The link server, an MCP server named `link`. Claude Code starts one with each session, and it lives as long as the session. It touches no pipe until its `connect` tool is called. Its other tools are `reply` and `disconnect`.
  - The watcher, `watch`. The session runs it with Claude Code's Monitor tool, which Claude Code offers on Windows only when Git Bash is installed. It prints one JSON line for each thing the session must act on, and nothing else. Each line wakes Claude. A monitor runs for at most 30 minutes, so the session starts it again when it expires.
  - The commands. [`connect.md`](../claude-plugin/commands/connect.md) tells the session what to do with each event and each game message.
- `.claude-plugin/marketplace.json` makes this repo the plugin marketplace `skychat-relay`, which people install `skychat` from.
- `scripts/` holds the build, package, format and check scripts, and the fake game.

The game and the link server exchange UTF-8 JSON, one object per line. The link server posts the session's status every 2 seconds, which is also how the game knows that a session is there.

devbench is not needed. A session that has its tools can use them to read the console selection.

## Run it from a checkout

You need Node 22.18 or newer, because the scripts and tests are TypeScript that Node runs directly. Install the packages in both places:

```powershell
npm install
cd claude-plugin/server
npm install
```

Then load the plugin by its path. The path must be absolute: Claude Code skips a relative one.

- **Terminal:** start each session with `claude --plugin-dir "<checkout>/claude-plugin"`.
- **VS Code panel** (Claude Code 2.1.280 or newer): add this to the user `settings.json`, then start a new conversation. In JSON, double each backslash of the path. If the setting is already there, add the object to its list. If the plugin does not appear, run **Developer: Reload Window** and start another.

  ```json
  "claudeCode.environmentVariables": [
    { "name": "CLAUDE_CODE_PLUGIN_DIRS", "value": "<checkout>\\claude-plugin" }
  ]
  ```

A plugin loaded this way is used in place of an installed one.

**After changing the server, run `npm run bundle`** in the repo's root, and start a new session. Claude Code runs the bundles in `claude-plugin/server/dist/`, not `src/`. They are committed, so that people who install the plugin need no npm packages. The command also writes the licence files in `claude-plugin/`. Commit everything it writes.

## The fake game

`scripts/fake-game.ts` stands in for Skyrim. It prints what the session posts, and sends each line you type as a message from the chat window.

It serves its own pipe, `\\.\pipe\SkyChat.fake`, because a session uses the game's pipe only when Skyrim serves it. Point the session at it: set the environment variable `SKYCHAT_PIPE` to `\\.\pipe\SkyChat.fake` where the session gets its environment, and start a new session. In JSON, double each backslash. While it is set, the session does not check what serves the pipe, and never finds the real game, so remove it afterwards.

1. Run `node scripts/fake-game.ts`. It prints `[fake-game] listening`.
2. Run `/skychat:connect` in the session. The fake game prints `[request] <name>`. If it does not, check in `/mcp` that the link server is loaded.
3. Type `/allow`. Expect `[session] connected`, then `[status] ready` and `[assistant] Connected to <name>`, in either order.
4. Type `hello`. Expect `[status] Claude is working` and `[ack] 1`, then the reply, then `[status] ready`.
5. Run `/skychat:disconnect`. About 10 seconds later it prints `[no session] no heartbeat for 10 s`.

| Type | Does |
| --- | --- |
| `/allow`, `/refuse` | answers a waiting session |
| `/choose N` | clicks the Nth answer button of the last reply. Ask Claude to offer choices first. |
| `/disconnect` | ends the connection, as the player can |
| Ctrl+C | stops the fake game |

`--no-confirm` allows every session at once. The real game has no such switch.

To see that no message is lost while the watcher is stopped, ask the session to stop its monitor and type a line. It is acknowledged, and after 10 seconds the status is `session is not listening`. Ask the session to start the watcher again, and the line is answered.

## Checks and versions

Before a release, run every check. It takes about a minute once the plugin has been built, and exits 1 if anything fails. `git status` must be clean too, because the bundle check compares the files on disk and not the commit.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/check.ps1
```

| | C++ | TypeScript | PowerShell |
| --- | --- | --- | --- |
| Formatting | clang-format | Prettier | PSScriptAnalyzer |
| Linting | clang-tidy and MSVC's `/analyze` | `tsc` and ESLint | PSScriptAnalyzer |
| Tests | Catch2, for everything that does not need the game | `node:test`, with a lower limit on coverage | none |

It also runs `npm audit`, and checks that the version is the same everywhere and that the bundle matches its source (`npm run bundle:check`).

- The clang tools need the "C++ Clang tools for Windows" component of Visual Studio 2022. PSScriptAnalyzer is downloaded into `.tools/` the first time.
- `scripts/format.ps1` formats everything, with 2-space indentation.
- To run only the server's tests, run `npm test` in `claude-plugin/server`.
- `git config blame.ignoreRevsFile .git-blame-ignore-revs` makes `git blame` skip the commit that only reformatted the code.

To change the version, run these two and commit the result. The first edits all eight places, or none if they disagree. The bundle holds the version too.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/set-version.ps1 <new version>
npm run bundle
```

`main` is what new users install, so it must always be fit to install. When the plugin needs a new DLL, [release it](#release) right after the merge, because new users get the plugin from `main` at once and the mod only from a release. People who have the plugin get a change only when the version goes up.

## Build and package

Building needs Visual Studio 2022, any edition (Build Tools is enough), with the "Desktop development with C++" workload, including its CMake tools and vcpkg. A newer Visual Studio may be installed too, but is not used.

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-plugin.ps1 -Test
powershell -NoProfile -ExecutionPolicy Bypass -File scripts/package.ps1
```

- The first builds `plugin/build/release/SkyChat.dll` and runs its unit tests. The first build is long, because vcpkg compiles CommonLibSSE-NG.
- Keep the checkout in a short path, or map one with `subst`. A long path breaks that build.
- The second does not build. It copies the DLL, `SkyChat.ini`, the fonts and the licences into `dist/SkyChat Relay/`, and prints the size and SHA256 of the DLL, the INI and the fonts.

With `-Zip`, `package.ps1` also makes the zip that people install, `dist/SkyChat Relay-<version>.zip`.

The zip also has a `fomod` folder ([`plugin/dist/fomod/`](../plugin/dist/fomod/)), an installer with no options that tells mod managers the mod's name and version. Without it, MO2 calls the mod "SkyChat" and uses the file's date as its version, because GitHub puts a dot in place of the space in the zip's name. A `meta.ini` in the zip would not help: MO2 writes its own version over it. `ModuleConfig.xml` lists the folders to install, so add a new top folder there too.

- With the FOMOD Plus plugin, "SkyChat Relay" is only one of the names in MO2's list, and the version is still the date.
- A download from Nexus gets its name and version from Nexus. Once there is a mod page, add its number to `info.xml` as `<Id>`, so that MO2 links a copy from GitHub to the page too.

To try a build without a zip, close Skyrim, copy `dist/SkyChat Relay` into the MO2 instance's `mods` folder, refresh MO2 and enable it. Disable the mod before a Wabbajack compile.

Whoever gets the DLL must also be able to get the source it was built from. The GPL requires it, and CommonLibSSE NG, which is built into the DLL, requires the GPL. The root `THIRD-PARTY-NOTICES.txt` has the notices of the libraries in the DLL.

**Game versions:** the DLL is built for Skyrim SE 1.5.97, 1.6 and 1.7 (up to 1.7.104), and finds the game's functions through Address Library. Only 1.6.1170 has been tested. Another version needs the SKSE, Address Library and SKSE Menu Framework made for it. VR most likely does not work, and the developers have no VR hardware to test with.

## Release

[`release.yml`](../.github/workflows/release.yml) builds the zip on GitHub, so that every release is made the same way from the tagged source.

1. Change the version, run every check, and merge to `main`.
2. Tag the merge and push the tag:

   ```powershell
   git tag v<version>
   git push origin v<version>
   ```

3. The workflow builds the DLL, runs its unit tests, and puts the zip on a draft release. That can take 45 minutes or more, because vcpkg compiles every library each time. It fails if the tag is not the project's version. The release's text comes from [`release-notes.md`](../.github/release-notes.md).
4. Install that zip, try it in the game, and publish the draft. Nobody else sees the release until then.

To get a zip without a release, run the workflow by hand from the repo's Actions tab. The zip is an artifact of the run.

## Window behaviour

### Connecting

- The game and the session can start in either order. `connect` looks for the game every 2 seconds, for 60 seconds.
- The window asks `A Claude session wants to connect: <name>`, with Allow and Refuse, which work only while typing. The name is the session's folder and tab title, such as `my-mod "Fix the quest marker"`, or `my-mod (Claude Code)` while the tab has no title. You can ask for another name when you connect. A renamed tab shows its new title at the next connect.
- The window opens by itself for the request, ready to type. It does not on the main menu or a loading screen, while the console or another text box is in use, or with `OpenOnConnect = false`. A HUD notice comes instead.
- Every connection must be allowed, and no setting turns that off. The Allow lasts until that connection ends. After Refuse, the session stops watching.
- One session is connected at a time. For another, the window asks `<new name> wants to take over from <old name>`. After Allow, the old session is told and stops watching.
- `/skychat:disconnect`, `/disconnect` in the game and closing the session all end the connection at once. If the game closes or crashes, the watcher reports it and the session stops watching.

### Modes

| Mode | Shift+F10 | The game |
| --- | --- | --- |
| closed | opens the window for typing | runs |
| typing | closes the window | is paused, and gets no keys |
| watching | goes back to typing | runs and has the keys. The window's background goes to 50%, and it takes no input. |

- Escape goes from typing to watching. While watching, Escape goes to the game. The title bar's X closes the window, from typing only.
- A draft is kept through a close or a switch to watching.
- Sending, by any key or button, stays in typing, so the game stays paused while you wait for a reply.
- From typing, the hotkey acts when the key is let go, and only if it is an F-key, Pause or Scroll Lock. [`SkyChat.ini`](../plugin/dist/SKSE/Plugins/SkyChat.ini) explains the settings and why the key is not Shift+F8.
- The hotkey does nothing while the console or a game text box has the keyboard.
- Typed keys, clicks and the mouse wheel are also kept from mods that read the game's input directly. The [known clashes](troubleshooting.md#other-mods-keys) are the exceptions.
- The pause is SKSE Menu Framework's Freeze Time, when that setting is on. The plugin undoes the blur the framework adds for its windows while you type, and gives it back afterwards. If the framework's F1 menu was open first, the game stays paused and blurred. If F1 opens while you type, its blur comes back when you stop.

### The prompt box

- Enter or the send button sends. Shift+Enter adds a line at the cursor, Ctrl+Enter at the end of the text. Holding Enter sends once.
- ImGui 1.90.8 has no word wrap in a multi-line box, so the window wraps by putting line breaks in place of spaces, and takes them out when it sends. A word wider than the box is not broken.
- Undo is off (Ctrl+Z does nothing), because ImGui would record each re-wrap as an undo step.
- Ctrl+Up and Ctrl+Down change the chat's text size while typing, in steps of 5%, from 50% to 200% of the framework's font size. Well above 100% the letters get softer, because they are scaled and not drawn again.
- These commands, typed as a whole message in any case, are for the window and are never sent. Anything else is, other slash commands included.

  | Command | Short | Does |
  | --- | --- | --- |
  | `/close` | `/c` | closes the window |
  | `/return` | `/r` | goes to watching, as Escape does |
  | `/disconnect` | `/d` | ends the connection |
  | `/help` | `/?` | lists the keys and commands, until the next message |

### Messages and replies

- The title is `SkyChat Relay | <name>`. It says `Disconnected` in place of the name when no session is allowed, or when the allowed one has posted nothing for 10 seconds.
- A message shows "sending", then "sent to session" when the link server has it. It shows "not delivered", with a Resend button, after 15 seconds without an answer from the link server, or at once when the title says `Disconnected`. The game keeps no queue.
- While Claude works, the last line of the chat shows a star, a changing verb and the seconds so far. It stays through progress replies (`done: false`). Other [statuses](troubleshooting.md#status-messages) show in a banner above the prompt box.
- A reply that arrives while the window is closed gives a HUD notice, "Claude replied".
- Replies are rendered as Markdown. Links are not clickable, and long lines in code blocks are cut off. If parsing fails, the reply shows as plain text. Your own messages are always plain.
- A reply can carry 2 to 6 answer options of up to 80 characters. They show as buttons under the latest reply only, and work only while typing. A click sends the option's text, and the buttons stay as a record with that one marked. Sending anything else removes them.
- The mod ships IBM Plex Sans and Mono, which SKSE Menu Framework loads at startup. `SkyChat-Heading` is a copy of Plex Sans SemiBold at 40 px, for headings. If a face fails to load, the window uses colours in place of bold and italic, and the game's font for prose.
- The fonts have only Latin-1 characters. Dashes, curly quotes, arrows and the like become plain stand-ins, and any other character shows as `?`.
- The window's place and size are saved once a move or resize settles. On a smaller screen the window is fitted to it.

### The log

`SkyChat.log` ([where it is](troubleshooting.md#logs)) records the pipe, each connection and why it closed, each change of mode (`Mode: <from> -> <to> (<reason>)`), the blur being taken away and given back, and whether each font loaded. `HUD callback skipped` means that the framework drew the window on a frame without the HUD callback, so the blur may be left on or off by mistake.

## Security in full

Nothing listens on the network. The game's pipe admits only the current Windows user, and rejects clients on other machines.

What this protects against:

- Web pages and other local HTTP clients. A browser cannot reach a named pipe.
- Other Windows users on the PC.
- A connection you did not see. Each one must be allowed in the window.
- A program that takes the pipe's name before the game starts and poses as the game. Before a session sends anything, it asks Windows which program serves the pipe. It connects only if that is `SkyrimSE.exe` or `SkyrimVR.exe`, run by your own Windows user. Otherwise it reports `not-the-game` and stops. The check goes by file name, so it does not stop a program run by your user that is also named `SkyrimSE.exe`.

To ask that, the link server runs [`owner.ps1`](../claude-plugin/server/src/owner.ps1) with Windows PowerShell and `-ExecutionPolicy Bypass` each time it tries to connect to the game. Windows' default policy on a PC runs no script files, so without the bypass the check could not run there. It applies to that one run of that one script and changes no setting on your PC.

What it does not protect against:

- Another SKSE DLL in the game, or a program running as you. Both can reach the pipe or the plugin's memory. Either could already act as you without the chat, so the chat adds nothing for them.

A game message is never your approval. Whoever sends it, it can ask Claude only for what the session's permission settings already allow without a prompt. Permission prompts are answered in Claude Code, never from the game.
