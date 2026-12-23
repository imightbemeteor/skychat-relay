# Public README and One-Command Setup Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers-extended-cc:subagent-driven-development (recommended) or superpowers-extended-cc:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Get the repo ready for a stranger to set SkyChat up from a short README, with the Claude Code side installed by one command that their agent runs.

**Architecture:** esbuild bundles the link server and its watcher into committed files, so an installed plugin needs no `npm install`. A marketplace file at the repo root makes the repo installable. The README and SETUP.md are rewritten short, and everything else they held moves to three files under `docs/`.

**Tech Stack:** TypeScript on Node 22.18+, esbuild 0.28.2, `node:test`, PowerShell 5.1, Claude Code plugins.

**Spec:** docs/superpowers/specs/2026-12-23-public-readme-design.md

## Global Constraints

- Work in the worktree `C:/repos/imightbemeteor/skychat-relay-public-readme`, branch `public-readme`. Another session uses the main checkout: do not touch it.
- Commits are authored by `imightbemeteor <279484484+imightbemeteor@users.noreply.github.com>` and end with `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`. `gh` defaults to another account, so run it as `GH_TOKEN=$(gh auth token --user imightbemeteor) gh ...`.
- No change to the DLL, the pipe protocol, the window or the version number (0.5.0).
- README.md is 500 words at most and SETUP.md 400, by `wc -w`.
- Each fact lives in one file; others link to it.
- Do not edit `docs/superpowers/` (except this plan's two files), `docs/parking-lot/completed/` or the wording of any dated "Tested" entry.
- 2-space indent. `scripts/format.ps1` decides the formatting.
- Do not make the repo public or publish a release. The user does that after making the mod page.

**User decisions (already made):**
- "anyone who finds it, it's going public"
- "all work for this should be committed under my other user, imightbemeteor"
- "bundle the server"
- "we could probably use a mermaid chart for that" (the "How it fits together" section)
- "let's save the actual change of visibility for after i make the modpage, so this can do everything up to making the repo public"
- "we need to be direct, simple, and easy to follow in the readme and setup instructions"

## Review Focus

1. The installed copy has no `node_modules`: the server must still start. (Task 1, `bundle.test.ts`)
2. The Windows user name has a space, so the plugin's path does too: the watch command must still run in Git Bash. (Task 1, same test)
3. The bundled server cannot find `owner.ps1`: every connect to the real game would end in `not-the-game`. The fake game skips that check, so nothing else would notice. (Task 1, second test)
4. Someone changes the server and forgets to rebuild: the check must fail and name the file. (Task 1, Step 6)
5. The user has only the VS Code extension and no `claude` command: SETUP.md must give a way that works. (Task 4 text, tried in Task 5)

---

### Task 1: Bundle the link server

**Goal:** The plugin runs from committed bundles that need no installed packages, and a check fails when they are out of date.

**Files:**
- Create: `scripts/bundle.ts`, `claude-plugin/server/test/bundle.test.ts`, `.gitattributes`
- Create (generated): `claude-plugin/server/dist/index.js`, `claude-plugin/server/dist/watch.js`, `claude-plugin/THIRD-PARTY-NOTICES.txt`, `claude-plugin/LICENSE`, `claude-plugin/LICENSE-EXCEPTIONS.md`
- Modify: `claude-plugin/.mcp.json`, `claude-plugin/server/src/index.ts:18`, `claude-plugin/server/src/owner.ts:13`, `claude-plugin/server/test/server.test.ts:15-22`, `claude-plugin/server/test/helpers.ts`, `package.json`, `package-lock.json`, `eslint.config.js:6`, `scripts/check.ps1`, `scripts/set-version.ps1`

**Acceptance Criteria:**
- [ ] A copy of `claude-plugin/` without `node_modules`, in a folder with a space in its name, connects to the fake game and its watcher prints a game message
- [ ] The path the bundle uses for `owner.ps1` exists
- [ ] `npm run bundle:check` passes on a clean tree, also with CRLF line endings, and exits 1 naming the file when the source has changed
- [ ] `claude-plugin/THIRD-PARTY-NOTICES.txt` has the licence text of every bundled package
- [ ] `check.ps1` runs the bundle check

**Verify:** `npm run bundle:check && cd claude-plugin/server && npm run coverage` → no stale files, all tests pass, coverage limits met

**Steps:**

- [ ] **Step 1: Install packages**

  `npm install` in the root and in `claude-plugin/server`, then `npm install --save-dev --save-exact esbuild@0.28.2` in the root.

- [ ] **Step 2: Write the failing tests in `claude-plugin/server/test/bundle.test.ts`**

  Move `findBash` and `bash` from `server.test.ts` to `helpers.ts`, export `bash`, and import it in both tests.

  A helper `installCopy(): string` copies `claude-plugin/` (without `node_modules`, `server/test` and `server/src/*.ts`) into `join(mkdtempSync(join(tmpdir(), 'sky chat ')), 'plugin')`. Take the server's command and arguments from the copy's `.mcp.json`, with `${CLAUDE_PLUGIN_ROOT}` replaced by the copy's path, so the test also covers that file. Start it with the temporary folder as `cwd`, and `SKYCHAT_PIPE` set to the fake game's path. Remove the folder afterwards.

  ```ts
  test('an installed copy with no node_modules and a space in its path connects and watches', { skip: !bash }, async () => {
    // connect with { name: 'Bundle' }
    assert.equal(game.pending()?.name, 'Bundle');
    assert.match(command, /^node "[^"\\]* [^"\\]*\/server\/dist\/watch\.js" /);
    // run `command` with bash -c, then:
    game.allow();
    game.emit('hello');
    await until(() => events.some((e) => e.event === 'message' && e.text === 'hello'));
  });

  test('the bundle finds owner.ps1', () => {
    const [, relative = ''] = bundle.match(/new URL\(["']([^"']*owner\.ps1)["']/) ?? [];
    assert.ok(relative);
    assert.ok(existsSync(new URL(relative, pathToFileURL(bundlePath))));
  });
  ```

- [ ] **Step 3: Run them to see them fail**

  Run: `cd claude-plugin/server && node --test test/bundle.test.ts`
  Expected: FAIL, `dist/index.js` does not exist.

- [ ] **Step 4: Write `scripts/bundle.ts` and make the source work from both folders**

  - `index.ts`: the watcher is `./watch.ts` when `import.meta.url` ends in `.ts`, else `./watch.js`. Rename `WATCH_JS` to `WATCH`.
  - `owner.ts`: `SCRIPT` uses `'../src/owner.ps1'`, which resolves from `src/` and from `dist/`.
  - `.mcp.json`: `${CLAUDE_PLUGIN_ROOT}/server/dist/index.js`.
  - `scripts/bundle.ts` works out every generated file in memory as `Map<string, string>` (path to content), then writes them, or with `--check` compares them. `--check` drops `\r` from both sides, prints each path that differs, says to run `npm run bundle`, and exits 1.
  - esbuild options: `absWorkingDir` is `claude-plugin/server`; `bundle: true`, `platform: 'node'`, `format: 'esm'`, `target: 'node22'`, `legalComments: 'none'`, `metafile: true`, `write: false`, not minified, so that people can read what they install. The SDK pulls in CommonJS packages, so add this banner:

    ```js
    import { createRequire as __createRequire } from 'node:module'; const require = __createRequire(import.meta.url);
    ```

  - Notices: for each package with bytes in the outputs, by the metafile, sorted by name: name, version and the text of its `LICENSE` file, laid out like the root `THIRD-PARTY-NOTICES.txt`. Throw if a package has no `LICENSE`. On 2026-12-23 there were eight: `@modelcontextprotocol/sdk`, `ajv`, `ajv-formats`, `fast-deep-equal`, `fast-uri`, `json-schema-traverse`, `zod`, `zod-to-json-schema`.
  - `LICENSE` and `LICENSE-EXCEPTIONS.md` are copied from the root.
  - Root `package.json` scripts: `"bundle": "node scripts/bundle.ts"`, `"bundle:check": "node scripts/bundle.ts --check"`.
  - `.gitattributes`: `claude-plugin/server/dist/** text eol=lf linguist-generated`.
  - `eslint.config.js`: ignore `'**/dist/'` in place of `'dist/'`.

- [ ] **Step 5: Build, and run the tests to see them pass**

  Run: `npm run bundle && cd claude-plugin/server && npm run coverage`
  Expected: PASS, coverage limits met.

- [ ] **Step 6: Prove that the check catches a stale bundle**

  Change a word in one of `STATE_TEXT`'s strings in `index.ts` and run `npm run bundle:check`. Expected: exit 1, naming `claude-plugin/server/dist/index.js`. Undo the change. Then convert `dist/index.js` to CRLF and run it again. Expected: exit 0. Restore the file.

- [ ] **Step 7: Add it to the release scripts**

  - `check.ps1`: a check named `bundle` in the first round and in `ValidateSet`, running `Invoke-Npm $repo @('run', 'bundle:check')`. Name it in the file's description.
  - `set-version.ps1`: the bundle holds the version too, so after a change it prints `Now run: npm run bundle`.

- [ ] **Step 8: Run the checks that apply, and commit**

  Run `scripts/check.ps1 -Only <name>` for `version`, `format`, `typecheck`, `ts-lint`, `ps-lint`, `bundle`, `server-tests` and `npm-audit`. The C++ is unchanged, so its checks wait for Task 5.
  Expected: each exits 0. Commit as `Ship the link server as a bundle, so installing it needs no npm`.

---

### Task 2: Make the repo a plugin marketplace

**Goal:** `claude plugin install skychat --marketplace <this repo>` installs a working plugin.

**Files:**
- Create: `.claude-plugin/marketplace.json`
- Modify: `claude-plugin/.claude-plugin/plugin.json`

**Acceptance Criteria:**
- [ ] `claude plugin validate .` passes with no warnings about the manifests
- [ ] Installing from the worktree into an empty Claude config folder lists `skychat@skychat-relay`, version 0.5.0, enabled
- [ ] The user's own Claude Code settings are unchanged

**Verify:** `claude plugin validate .` → `Validation passed`

**Steps:**

- [ ] **Step 1: Add the marketplace file**

  ```json
  {
    "name": "skychat-relay",
    "description": "SkyChat Relay: talk to Claude Code from a chat window inside Skyrim.",
    "owner": { "name": "imightbemeteor" },
    "plugins": [
      {
        "name": "skychat",
        "source": "./claude-plugin",
        "description": "Talk to this Claude Code session from the in-game Skyrim chat window."
      }
    ]
  }
  ```

  In `plugin.json`, add `"author": { "name": "imightbemeteor" }`, `"repository": "https://github.com/imightbemeteor/skychat-relay"` and `"license": "GPL-3.0-or-later"`. No version in `marketplace.json`: `plugin.json` has it.

- [ ] **Step 2: Validate**

  Run: `claude plugin validate .`
  Expected: `Validation passed`. Advice about the README's install line is settled in Task 4.

- [ ] **Step 3: Install into an empty config folder**

  Use a new folder in the scratchpad as `CLAUDE_CONFIG_DIR`, and unset `CLAUDE_CODE_PLUGIN_DIRS`, which would load the main checkout's copy as well:

  ```bash
  env -u CLAUDE_CODE_PLUGIN_DIRS CLAUDE_CONFIG_DIR="$tmp" claude plugin install skychat --marketplace "$(cygpath -m "$PWD")"
  env -u CLAUDE_CODE_PLUGIN_DIRS CLAUDE_CONFIG_DIR="$tmp" claude plugin list
  ```

  Expected: `skychat@skychat-relay`, `Version: 0.5.0`, `Status: ✔ enabled`. Delete the folder.

- [ ] **Step 4: Format, and commit** as `Make the repo a Claude Code plugin marketplace`.

---

### Task 3: Move the detail out of the README

**Goal:** Everything the short README will not hold has one home under `docs/`.

**Files:**
- Create: `docs/development.md`, `docs/troubleshooting.md`, `docs/test-log.md`
- Modify: `README.md`, `scripts/set-version.ps1:40`

**Acceptance Criteria:**
- [ ] `docs/test-log.md` has every dated entry of the README's "Tested" section, word for word
- [ ] Each README and SETUP.md section is moved, kept for Task 4, or on the dropped list below
- [ ] `set-version.ps1 -Check` passes, reading the zip's name from `docs/development.md`
- [ ] No file under `docs/` that this task creates mentions the `.mcp.json` fallback, `npm install` as a step for users, or allow rules

**Verify:** `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/set-version.ps1 -Check` → `Version 0.5.0 in all 8 places.`

**Steps:**

- [ ] **Step 1: Create the three files from the existing text**

  Cut and tighten; do not add claims. Correct what Tasks 1 and 2 changed.

  | From | To |
  | --- | --- |
  | README "How it fits together" (diagram and parts) | development.md, "How it works" |
  | README "What the session does with a game message" | development.md, a link to `claude-plugin/commands/connect.md`, which already says it |
  | README "Connect and disconnect", "Title and status banner", "Use" | development.md, "Window behaviour" |
  | README "Build", "Package", SETUP.md's Visual Studio notes | development.md, "Build and package" |
  | README "Try it without the game" (SETUP.md step 5 repeats it) | development.md, "The fake game" |
  | README "Tests" (checks, versions, blame) | development.md, "Checks and versions" |
  | README "Security" | development.md, "Security in full" |
  | README "Tested" | test-log.md, unchanged, newest first |
  | SETUP.md "If something's wrong", README status table | troubleshooting.md |

  Dropped: the `.mcp.json` fallback, allow rules, the notes on sharing a `mods` folder with the author, and "not a plugin marketplace".

- [ ] **Step 2: Write what is new in `docs/development.md`**

  - Running from a checkout: `npm install` in the root and in `claude-plugin/server`, then `claude --plugin-dir "<checkout>/claude-plugin"`, or `CLAUDE_CODE_PLUGIN_DIRS` through the `claudeCode.environmentVariables` setting for the VS Code panel. A plugin loaded this way is used in place of an installed one.
  - After changing the server: `npm run bundle`. Claude Code runs the bundle, not `src/`.
  - Releases: `main` is what new users install, and installed users get a change only when the version goes up. After `set-version.ps1`, run `npm run bundle`.

- [ ] **Step 3: Adapt `docs/troubleshooting.md` to an installed plugin**

  - `/skychat:connect` is missing: start a new session; check `claude plugin list`; install again.
  - Updating: `claude plugin update skychat@skychat-relay`, then a new session. Install the matching zip too. Claude Code does not update plugins from other marketplaces by itself unless the user turns that on.
  - Permission prompts: answer them in Claude Code. The watcher's may come back after an update.

- [ ] **Step 4: Point `set-version.ps1` at `docs\development.md`** in place of `README.md`, run the Verify command, and commit as `docs: move the detail out of the README`.

---

### Task 4: Write the README and SETUP.md

**Goal:** A stranger can follow the README, and their agent can follow SETUP.md.

**Files:**
- Modify: `README.md`, `SETUP.md`, `docs/parking-lot/README.md`
- Move: `docs/parking-lot/2026-12-22-easiest-possible-setup.md` to `docs/parking-lot/completed/`

**Acceptance Criteria:**
- [ ] README.md is at most 500 words and SETUP.md at most 400
- [ ] The text is that of Steps 1 and 2, apart from corrections of fact
- [ ] Every relative link in README.md, SETUP.md and the three `docs/` files points at a file that exists
- [ ] `claude plugin validate .` no longer asks for an install line

**Verify:** `wc -w README.md SETUP.md` → at most 500 and 400

**Steps:**

- [ ] **Step 1: Replace `README.md` with this**

  ````markdown
  # SkyChat Relay

  Talk to Claude Code from a chat window inside Skyrim. You type in the game, Claude works on your PC, and the answers appear in the game.

  ## You need

  - Skyrim SE 1.6.1170 with [SKSE](https://skse.silverlock.org/), [Address Library](https://www.nexusmods.com/skyrimspecialedition/mods/32444) and [SKSE Menu Framework](https://www.nexusmods.com/skyrimspecialedition/mods/120352) 3. Other versions are untested, and VR most likely does not work.
  - [Claude Code](https://code.claude.com/docs/en/setup) 2.1.292 or newer, in a terminal or in VS Code.
  - [Node.js](https://nodejs.org/) 22.18 or newer, and [Git for Windows](https://git-scm.com/downloads/win).

  ## Set up

  **1. Install the mod.** Download the zip from [Releases](https://github.com/imightbemeteor/skychat-relay/releases/latest), install it with your mod manager and enable it.

  **2. Set up Claude Code.** Paste this into Claude Code:

  ```text
  Read https://raw.githubusercontent.com/imightbemeteor/skychat-relay/main/SETUP.md and set up SkyChat for me.
  ```

  Or run the command yourself:

  ```text
  claude plugin install skychat --marketplace imightbemeteor/skychat-relay
  ```

  **3. Connect.** Load a save in Skyrim. Start a **new** Claude Code session and run `/skychat:connect`. Click **Allow** in the game, answer any permission prompts in Claude Code, and say hello.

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
  | `/help` | lists every key and command |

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
  ````

  If the user has supplied a screenshot, it goes under the first paragraph. Without one, leave no placeholder.

- [ ] **Step 2: Replace `SETUP.md` with this**

  ````markdown
  # Setting up SkyChat: instructions for the agent

  You are setting up the Claude Code side of SkyChat for the user. It is one plugin. The user installs the Skyrim mod themselves.

  Do not edit permission settings, change anything in the game's or mod manager's folders, or clone this repository.

  ## 1. Check

  | Run | Needs |
  | --- | --- |
  | `node --version` | 22.18 or newer |
  | `git --version` | any (Git for Windows) |
  | `claude --version` | 2.1.292 or newer |

  If Node or Git is missing or too old, tell the user what to install and stop. If only `claude` is not found, go on: use the second way in step 2.

  ## 2. Install the plugin

  ```text
  claude plugin install skychat --marketplace imightbemeteor/skychat-relay
  ```

  If there is no `claude` command, as can happen with only the VS Code extension, ask the user to do this in the Claude Code panel:

  1. Type `/plugins` and open the **Marketplaces** tab.
  2. Add `imightbemeteor/skychat-relay`.
  3. On the **Plugins** tab, find `skychat`, click **Install** and choose **Install for you**.

  ## 3. Check that it worked

  `claude plugin list` shows `skychat@skychat-relay` as enabled. If the install failed, show the user the error. Do not work around it.

  ## 4. Tell the user what is left

  1. Install and enable the mod, if they have not: https://github.com/imightbemeteor/skychat-relay/releases/latest. It needs SKSE, Address Library and SKSE Menu Framework 3.
  2. Start Skyrim and load a save.
  3. Start a **new** Claude Code session. This one does not have the plugin yet.
  4. Run `/skychat:connect` there, and click **Allow** in the game.
  5. Answer the permission prompts in Claude Code. Choosing not to be asked again saves leaving the game later.

  If something goes wrong: https://github.com/imightbemeteor/skychat-relay/blob/main/docs/troubleshooting.md
  ````

- [ ] **Step 3: Close the parked item**

  Add a `## Resolution` to `2026-12-22-easiest-possible-setup.md` that names the spec, move the file to `completed/`, fix the links that breaks, and take its row out of the table in `docs/parking-lot/README.md`.

- [ ] **Step 4: Check, and commit**

  Run the Verify command, `claude plugin validate .`, and a check of each relative link and its heading. Open each external link once. Commit as `docs: a short README, and a SETUP.md for the agent`.

---

### Task 5: Merge, draft the release and test it

**Goal:** `main` holds the finished work, a release is drafted, and the setup has been followed in the game, with the repo still private.

**Files:**
- Create: `docs/parking-lot/2026-12-23-go-public.md`
- Modify: `docs/parking-lot/README.md`, `docs/test-log.md` (a dated entry)

**Acceptance Criteria:**
- [ ] `check.ps1` passes in full on the merged code
- [ ] A draft release has a zip built from `main`; it is not published, and the repo is still private
- [ ] The README's steps lead to an answered message in the game, from a terminal session and from a VS Code panel session, with the plugin installed from GitHub and not from a checkout
- [ ] The VS Code `/plugins` steps in SETUP.md match what the panel shows
- [ ] The go-public checklist is parked

**Verify:** `GH_TOKEN=$(gh auth token --user imightbemeteor) gh repo view imightbemeteor/skychat-relay --json visibility` → `PRIVATE`

**Steps:**

- [ ] **Step 1: Ask the user whether the first release stays at 0.5.0**

  Open because the spec keeps the number, but the review fixes changed the DLL after the 0.5.0 zip was built. If testers have that zip, two different builds would share a number, and 0.5.1 avoids that. If nobody has it, 0.5.0 is fine.

- [ ] **Step 2: Pull request and merge**

  The branch is based on `chat-commands`, which belongs to the other session. Wait until the user has merged that one. Then bring in `main`, run `npm run bundle:check`, push, open the pull request and merge it.

- [ ] **Step 3: Build and draft the release from `main`**

  Run `scripts/check.ps1`, then package and zip as `docs/development.md` says. An older `dist/SkyChat Relay-0.5.0.zip` exists: ask before replacing it. Create the release with `gh release create --draft` and the zip.

- [ ] **Step 4: Follow the README with the user**

  The user follows it in the game, once from a terminal and once from the VS Code panel, with `CLAUDE_CODE_PLUGIN_DIRS` removed for the test. While the repo is private, three things differ: Git must be signed in as `imightbemeteor`, the agent reads SETUP.md from disk, because the raw link does not open, and the zip comes from `dist/`. Fix what does not match.

- [ ] **Step 5: Park the go-public checklist** in `docs/parking-lot/2026-12-23-go-public.md`, type `enhancement`, pick up when the mod page is made:

  1. Decide whether the working notes go public as they are. `docs/parking-lot/` has ideas and testers' feedback, and one note names a tester; `docs/superpowers/` has designs and plans. Deleting files keeps them in the git history. Keeping them out entirely means rewriting the history or publishing a fresh repo, which breaks existing clones.
  2. Search the tracked files and the history for secrets and personal details.
  3. Point the README's and SETUP.md's download links at the mod page, if that is where people should get the mod.
  4. Make the repo public, then publish the drafted release.
  5. With no GitHub login and an empty `CLAUDE_CONFIG_DIR`, run the install command, and open the raw SETUP.md link and the download link.

  Do not write the tester's name in it.

- [ ] **Step 6: Add the result to `docs/test-log.md`**, with what passed and what was not tried, and commit. Going public is not part of this plan.
