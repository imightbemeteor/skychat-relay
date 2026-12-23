# Short README and one-command agent setup: design

Approved by the user in conversation on 2026-12-23.

## Why

The repo is going public, for anyone who finds it. The README and SETUP.md are about 8,800 words, repeat each other, and mix using the mod with building it. They should be direct, simple and easy to follow, and an agent should be able to set up the agent side for the user.

## Goals

- A stranger with a working SKSE setup gets from the README to a connected chat without help.
- The user pastes one prompt, and Claude sets up the Claude Code side.
- No checkout, `npm install`, plugin path, environment variable or hand-edited settings.

## Not in this work

- Support for agents other than Claude Code.
- Connecting without `/skychat:connect`.
- Changes to the DLL, the pipe protocol or how the window behaves.
- A Nexus page.

## What would make it a failure

- The README grows back into a reference manual.
- Setup works only on a PC that already has the repo.
- The agent edits the user's permission settings or the MO2 instance.

## Approaches

How the link server gets its npm packages on a user's PC:

| | Trade-off |
| --- | --- |
| **Bundle, committed (chosen by the user)** | Nothing extra to install. The build must be redone when the server changes, so a check enforces it. |
| `npm install` from a startup hook | No build file, but the first session needs npm and a network, and the server may start before its packages arrive. |
| Publish to npm, run with `npx` | Clean repo, but adds an account, a second release step and a download. |

Tried on 2026-12-23 in a throwaway copy: the bundle (611 KB, plus 3 KB for the watcher) started and listed its tools with no `node_modules`, and the plugin installed through a marketplace file in the repo. Not tried: installing from GitHub, a connection through the bundle, and the VS Code panel.

## The plugin

- **Marketplace:** `.claude-plugin/marketplace.json` at the repo root, named `skychat-relay`, lists the plugin `skychat` from `./claude-plugin`. The install is one command:

  ```text
  claude plugin install skychat --marketplace imightbemeteor/skychat-relay
  ```

- **Bundle:** esbuild, a dev dependency of the root package, builds `index.ts` and `watch.ts` into `claude-plugin/server/dist/`. `.mcp.json` starts `dist/index.js`. The bundled server must hand out the bundled watcher's path, and must still find `owner.ps1`.
- **Checks:** `check.ps1` gains one that rebuilds the bundle and fails if the committed one differs, whatever the line endings. A test starts the bundle from a folder with no `node_modules`, connects it to the fake game and runs its watcher.
- **Licences:** the bundle contains eight packages (MIT, ISC and BSD-3-Clause). Their notices, and the project's licence, go inside `claude-plugin/`, so an installed copy has them.
- **Updates:** Claude Code tells versions apart by the number in `plugin.json`, so a change reaches installed users only with a new version. `main` must therefore always be fit to install.

## The documents

| File | Reader | Holds |
| --- | --- | --- |
| `README.md`, 500 words at most | anyone | What it is, requirements, three setup steps, chart, keys and commands, settings, security in brief, links |
| `SETUP.md`, 400 words at most | the user's agent | Checks, the install command, what to hand back to the user |
| `docs/troubleshooting.md` | a user who is stuck | The symptom table and the status messages |
| `docs/development.md` | contributors | Internals, build, package, fake game, tests, versioning, full window behaviour, full security notes |
| `docs/test-log.md` | contributors | The dated "Tested" entries, unchanged |

Each fact lives in one file, and the others link to it. The untested `.mcp.json` fallback is dropped.

### README outline

```text
# SkyChat Relay
Talk to Claude Code from a chat window inside Skyrim.
[screenshot, when there is one]

## You need
Skyrim SE 1.6.1170 with SKSE and Address Library, SKSE Menu Framework 3, Claude Code,
Node 22.18+, Git for Windows. VR and other game versions: untested.

## Set up
1. Install the mod. Download the zip from Releases, install it in MO2, enable it.
2. Set up Claude Code. Paste this into Claude Code:
     Read https://raw.githubusercontent.com/imightbemeteor/skychat-relay/main/SETUP.md
     and set up SkyChat for me.
   Or run the install command yourself.
3. Connect. Load a save, start a new Claude Code session, run /skychat:connect,
   and click Allow in the game.

## How it works        the chart and two sentences
## Keys and commands   one table
## Settings            hotkey, open on connect, text size
## Security            three or four lines, linking to the full notes
## More                troubleshooting, development, licence
```

The chart:

```mermaid
flowchart LR
  You([You, in Skyrim]) <--> Window[Chat window<br/>SkyChat.dll]
  Window <-->|named pipe, this PC only| Link[Link server]
  Link <--> Claude[Your Claude Code session]
```

### What SETUP.md tells the agent

1. Check Node, Git Bash and the Claude Code version. If one is missing, say so and stop.
2. Run the install command. If `claude` is not on the PATH, as can happen with only the VS Code extension, give the user the steps for the extension's own plugin screen.
3. Confirm with `claude plugin list`.
4. Tell the user what is left for them: install the mod if they have not, start a new session, run `/skychat:connect`, answer the permission prompts, and click Allow.

It also tells the agent what not to do: edit permission settings, change the MO2 instance, or touch anything while Skyrim is running.

## Going public

This work ends with everything merged, a release drafted and the setup tested, with the repo still private. The user makes it public after making the mod page.

Until then the setup works only for people with access to the repo. What is left for that day is parked as a checklist, including whether the working notes go public. `docs/parking-lot/` and `docs/superpowers/` are in the history, with testers' feedback and one tester's name.

## Left to the builder

- How the server finds the watcher and `owner.ps1` from both `src/` and `dist/`.
- Formatter, linter and line-ending settings for the bundle.
- `set-version.ps1` looks for the zip's name in the README. That line moves to `docs/development.md`, and the script must follow it.
- Moving the parked "easiest possible setup" note to `completed/` when this is done.

## Calls made for the user, open to change

- The mod is installed by hand in MO2, not by the agent.
- Users answer the permission prompts on first connect; the docs no longer list allow rules. The watcher's prompt may come back after an update, because its path contains the version.
- This work does not change the version number.
- The word limits above.
