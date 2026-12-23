# SkyChat Rename Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers-extended-cc:subagent-driven-development (recommended) or superpowers-extended-cc:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Rename the repo, the Skyrim mod and the Claude Code plugin to SkyChat, and release that as 0.4.0.

**Architecture:** One scripted replacement renames every identifier in the live files, so both sides of the pipe change in the same commit. Prose that a replacement cannot fix is edited by hand. The GitHub repo and the local folder are renamed last.

**Tech Stack:** C++23 (CMake, CommonLibSSE-NG), TypeScript on Node, PowerShell, Git Bash.

**Spec:** docs/superpowers/specs/2026-12-22-skychat-rename-design.md

## Global Constraints

- New names are exactly those in the spec's table.
- No change in behaviour, in the pipe's messages, or in texts about Claude such as "Claude is working".
- Keep the folder `claude-plugin/` and the MCP server name `link`.
- Do not edit `docs/superpowers/` (except to add these two files), `docs/parking-lot/completed/`, or existing entries under "### Tested" in the README.
- 2-space indent. `scripts/format.ps1` decides the formatting.
- Commits end with `Co-Authored-By: Claude Opus 5.6 <noreply@anthropic.com>`.

**User decisions (already made):**
- "i think the skill could shortened to "skychat"", then agreed to SkyChat for everything. The repo was first to be `skychat-skyrim`; the user chose `skychat-relay` during the in-game test.
- Claude stays the first and only agent for now. Agent profiles are parked.

## Review Focus

A rename adds no logic to unit-test. Each of these is covered by a check in the task named.

1. The two sides use different pipe names: the session reports that the game was not found. (Task 1, Step 5)
2. The heading font's file and its name in `Look.cpp` differ: headings silently lose their font. (Task 1, Step 5; Task 4, Step 4)
3. The old and new mods are both enabled: one key press opens two windows. (Task 2, Step 3; Task 4, Step 2)
4. Only the mod or only the plugin is updated: they never connect. (Task 2, Step 3)
5. A stale `ClaudeChat.dll` in a build or package folder gets shipped. (Task 1, Step 6; Task 3, Step 3)

---

### Task 1: Rename every identifier

**Goal:** All live code, scripts and docs use the new names, and both test suites pass.

**Files:**
- Rename: `plugin/dist/SKSE/Plugins/ClaudeChat.ini`, `plugin/dist/SKSE/Plugins/Fonts/ClaudeChat-Heading.json`, `plugin/dist/SKSE/Plugins/Fonts/ClaudeChat-Heading.ttf` (to `SkyChat...`)
- Modify: every tracked file outside `docs/` that has an old name (about 95)

**Acceptance Criteria:**
- [ ] Outside `docs/`, old names remain only under "### Tested" in `README.md`.
- [ ] `Link.cpp` and `gamepipe.ts` both use the pipe `SkyChat.v1`.
- [ ] A clean build makes `plugin/build/release/SkyChat.dll`, and the C++ and link server tests pass.

**Verify:** `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/build-plugin.ps1 -Test` → `100% tests passed`, then `Built ...\SkyChat.dll`

**Steps:**

- [ ] **Step 1: Make the branch and commit the waiting docs**

`main` has uncommitted docs: the parked agent-profiles item with its README row, the spec, and this plan.

```bash
git switch -c skychat-rename
git add docs/parking-lot && git commit -m "docs: park agent profiles"
git add docs/superpowers && git commit -m "docs: SkyChat rename design and plan"
```

- [ ] **Step 2: Rename the three files**

```bash
cd plugin/dist/SKSE/Plugins
git mv ClaudeChat.ini SkyChat.ini
git mv Fonts/ClaudeChat-Heading.json Fonts/SkyChat-Heading.json
git mv Fonts/ClaudeChat-Heading.ttf Fonts/SkyChat-Heading.ttf
cd -
```

- [ ] **Step 3: Replace the names**

In Git Bash, from the repo's root. The order matters, and `-b` keeps the line endings. These commands were tried on a clone.

```bash
R='s/Claude Chat Relay/SkyChat/g; s/Claude Chat/SkyChat/g; s/ClaudeChat/SkyChat/g; s/CLAUDECHAT/SKYCHAT/g; s/claudechat/skychat/g; s/skyrim-chat/skychat/g; s/ingame-claude-chat/skychat-relay/g'
git grep -lzIiE 'claude ?chat|skyrim-chat|ingame-claude' -- . ':!docs' ':!README.md' | xargs -0 sed -b -i "$R"
sed -b -i "/^### Tested/,\$!{ $R }" README.md
```

- [ ] **Step 4: Repair the README's diagram, then format**

`SkyChat.dll` is three characters shorter than the old name. Add three spaces after it in the "How it fits together" diagram, so the box's right edge lines up again. Then run `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/format.ps1`.

- [ ] **Step 5: Check the names**

```bash
git grep -nIiE 'claude ?chat|skyrim-chat|ingame-claude' -- . ':!docs'
git grep -nF 'SkyChat.v1' -- plugin/src claude-plugin/server/src
git grep -n 'SkyChat-Heading' -- plugin/src && ls plugin/dist/SKSE/Plugins/Fonts
```

Expected: the first prints only README lines under "### Tested". The second includes `Link.cpp` and `gamepipe.ts`. The third shows `"SkyChat-Heading"` in `Look.cpp`, and the `.json` and `.ttf` with that name.

- [ ] **Step 6: Build from clean and test**

Delete `plugin/build/release` and `plugin/build/analyze` first. They are ignored build output, and would otherwise keep the old DLL. Run the Verify command, then `npm test` in `claude-plugin/server`: all pass.

- [ ] **Step 7: Commit** `Rename to SkyChat: the mod, the Claude Code plugin and the pipe`

---

### Task 2: Fix the prose and add upgrade steps

**Goal:** The docs introduce SkyChat correctly and tell existing users how to move over.

**Files:**
- Modify: `README.md` (title, introduction, "Tested"), `SETUP.md`, `docs/parking-lot/2026-12-22-work-with-any-llm-provider.md`

**Acceptance Criteria:**
- [ ] The README's title is `# SkyChat`, and its introduction says it works with Claude Code today.
- [ ] `SETUP.md` has the section "Coming from Claude Chat Relay", with all six steps.
- [ ] The existing "Tested" entries are unchanged.

**Verify:** `git grep -nIiE 'claude ?chat|skyrim-chat|ingame-claude' -- . ':!docs'` → only the README's "Tested" part, and `SETUP.md`'s new section and allow-rule note

**Steps:**

- [ ] **Step 1: README introduction.** Replace the title and the first paragraph with:

```markdown
# SkyChat

A chat window inside Skyrim SE for talking to an AI coding agent you already have open on the same PC. It works with Claude Code today, in the VS Code panel or in a terminal.
```

- [ ] **Step 2: README "Tested".** Add this line under the heading, before the list: `Entries from before 0.4.0 use the old names: Claude Chat Relay, ClaudeChat and skyrim-chat.`

- [ ] **Step 3: SETUP.md.** Add this section just before "## If something's wrong":

```markdown
## Coming from Claude Chat Relay (0.3.3 or older)

SkyChat is the new name of Claude Chat Relay. Update the mod and the Claude Code plugin together: an old one and a new one never find each other, and the session says the game was not found. Do this with Skyrim closed.

1. Install `SkyChat` (step 4) and untick `Claude Chat Relay` in MO2. With both enabled, the same key opens two windows.
2. Update this repo's checkout, and start a new Claude Code conversation. The commands are now `/skychat:connect` and `/skychat:disconnect`.
3. If you added allow rules, change `skyrim-chat` to `skychat` in them.
4. If you changed the hotkey or `OpenOnConnect`, make the same change in `SkyChat.ini`.
5. To keep the window's position and text size, go to the SKSE log folder (step 2) and rename `ClaudeChat.window.ini` to `SkyChat.window.ini`.
6. If you set `CLAUDECHAT_PIPE`, it is now `SKYCHAT_PIPE`.
```

In the "Allow rules" notes, change "the plugin names were confirmed in the try-out" to "this form was confirmed in the try-out, when the plugin was named `skyrim-chat`".

- [ ] **Step 4: The parked item on other providers.** In its Notes, replace "the mod's name, the pipe's name, and texts such as" with "texts such as", and end that bullet with "The names became neutral with the rename to SkyChat (0.4.0)."

- [ ] **Step 5: Commit** `docs: introduce SkyChat, and how to move from Claude Chat Relay`

---

### Task 3: Version 0.4.0, full check and package

**Goal:** A checked 0.4.0 package, ready to install.

**Files:**
- Modify: the seven files `scripts/set-version.ps1` lists
- Create (ignored by git): `dist/SkyChat/`, `dist/SkyChat-0.4.0.zip`

**Acceptance Criteria:**
- [ ] `scripts/check.ps1` ends with `All checks passed.`
- [ ] `dist/SkyChat` has no file or folder with an old name.

**Verify:** `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/check.ps1` → `All checks passed.`

**Steps:**

- [ ] **Step 1: Set the version:** `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/set-version.ps1 0.4.0` → `Version 0.3.3 -> 0.4.0 in 8 places:`
- [ ] **Step 2: Run the Verify command.** If `npm-audit` alone fails on a new advisory, report it. It is not part of the rename.
- [ ] **Step 3: Package.** Run `scripts/package.ps1`, then the README's `tar.exe` command to make the zip. `find dist/SkyChat -iname '*claude*'` prints nothing. Leave the older packages in `dist/` alone.
- [ ] **Step 4: Commit** `Version 0.4.0`

---

### Task 4: Install and try it in the game (needs the user)

**Goal:** SkyChat 0.4.0 connects and answers in Skyrim.

**Files:**
- Create: `mods\SkyChat` in the CSVO and NS3 PBR instances
- Modify: `README.md` ("Tested")

**Acceptance Criteria:**
- [ ] The user reports that connect, Allow, one message and its answer, and disconnect all work.
- [ ] `SkyChat.log` shows the pipe `SkyChat.v1` served and `Font SkyChat-Heading: loaded`.
- [ ] The window opened where it was before the rename.

**Verify:** read `SkyChat.log` in the SKSE log folder (SETUP.md, section 2) → both lines above are there

**Steps:**

- [ ] **Step 1: Copy the mod.** Check with `tasklist` that Skyrim is closed, and ask the user before writing to the modlists. Copy `dist/SkyChat` to CSVO's `mods` folder. NS3 PBR is shared with another PC, profiles included, and that PC's checkout must be updated at the same time. So copy the mod there, and switch the mods there, only when the user says that PC is ready. Neither installed INI was changed from the shipped one, so there are no settings to carry over.
- [ ] **Step 2: The user switches mods.** In MO2: refresh (F5), untick `Claude Chat Relay`, tick `SkyChat`. Do not delete the old mod yet.
- [ ] **Step 3: Keep the window's place.** In the SKSE log folder, copy `ClaudeChat.window.ini` to `SkyChat.window.ini`.
- [ ] **Step 4: The user tries it.** Start a new Claude Code conversation (the plugin's path has not changed), start the game, run `/skychat:connect`, Allow it, send a message that asks for an answer with a heading, then run `/skychat:disconnect`.
- [ ] **Step 5: Record it.** Add an entry at the top of the "Tested" list with the date, the modlist, what passed and what was not checked. Commit `docs: SkyChat 0.4.0 tested in the game`.

---

### Task 5: Merge, and rename the GitHub repo

**Goal:** `main` has the rename, and the repo is `imightbemeteor/skychat-relay`.

**Files:** none

**Acceptance Criteria:**
- [ ] The user has merged the pull request.
- [ ] `git ls-remote origin` works with the new address.
- [ ] The repo is still private.

**Verify:** `GH_TOKEN=$(gh auth token -u imightbemeteor) gh repo view imightbemeteor/skychat-relay --json nameWithOwner,visibility,description` → the new name, `PRIVATE`, the new description

**Steps:**

- [ ] **Step 1: Open the pull request.** Commit this plan's `.tasks.json` first, or the switch to `main` in Step 2 fails. Push the branch and open the pull request for the user to merge. Run each `gh` command as the repo's owner, with `GH_TOKEN=$(gh auth token -u imightbemeteor)`.
- [ ] **Step 2: Rename, after the merge and with the user's go-ahead.** `skychat-relay` was free on 2026-12-22.

```bash
export GH_TOKEN=$(gh auth token -u imightbemeteor)
gh repo rename skychat-relay --repo imightbemeteor/ingame-claude-chat --yes
gh repo edit imightbemeteor/skychat-relay --description "In-game AI agent chat window for Skyrim SE. Works with Claude Code." --add-topic skyrim
git remote set-url origin https://github.com/imightbemeteor/skychat-relay.git
git switch main && git pull
```

GitHub redirects the old address, so other checkouts keep working until their remote is updated.

---

### Task 6: Rename the local folder (optional, done by the user)

**Goal:** The checkout is `C:\repos\imightbemeteor\skychat-relay`, with its Claude Code history and memory kept.

**Files:**
- Modify: `%APPDATA%\Code\User\settings.json` (`CLAUDE_CODE_PLUGIN_DIRS`)

**Acceptance Criteria:**
- [ ] A new conversation in the renamed folder offers `/skychat:connect` and still has the project's memory.

**Verify:** `/mcp` in a new conversation → `plugin:skychat:link` is connected

**Steps:**

- [ ] **Step 1: Hand the user these commands.** A session cannot rename the folder it runs in. The user closes VS Code and every Claude Code session, then runs this in PowerShell:

```powershell
Rename-Item C:\repos\imightbemeteor\ingame-claude-chat skychat-relay
Rename-Item "$HOME\.claude\projects\c--repos-imightbemeteor-ingame-claude-chat" c--repos-imightbemeteor-skychat-relay
Remove-Item -Recurse -Force C:\repos\imightbemeteor\skychat-relay\plugin\build, C:\repos\imightbemeteor\skychat-relay\plugin\vcpkg_installed
```

The second line keeps the conversations and memory, which Claude Code stores by folder path. Run it before opening the new folder, or Claude Code makes a new history folder first. The third deletes build output: CMake refuses a build folder that has moved, and the libraries in `vcpkg_installed` carry the old folder's name into the DLL. The next build is long.

- [ ] **Step 2: Update the plugin's path.** In VS Code's user `settings.json`, change `ingame-claude-chat` to `skychat-relay` in the value of `CLAUDE_CODE_PLUGIN_DIRS`, then open the renamed folder and start a new conversation.
