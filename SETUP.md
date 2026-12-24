# Setting up SkyChat: instructions for the agent

You are setting up the Claude Code side of SkyChat for the user. It is one plugin. The user installs the Skyrim mod themselves.

Do not edit permission settings, change anything in the game's or mod manager's folders, or clone this repository.

## 1. Check

| Run | Needs |
| --- | --- |
| `node --version` | 22.18 or newer |
| `git --version` | any (Git for Windows) |
| `claude --version` | 2.1.292 or newer |

If Node or Git is missing or too old, tell the user what to install, then to close and reopen VS Code or the terminal and paste the prompt again. Stop there. If `claude` is too old, ask the user to run `claude update` (or `winget upgrade Anthropic.ClaudeCode`, if WinGet installed it), and check the version again before going on. If only `claude` is not found, go on: use the second way in step 2.

## 2. Install the plugin

```text
claude plugin install skychat --marketplace imightbemeteor/skychat-relay
```

If there is no `claude` command, as can happen with only the VS Code extension, ask the user to do this in the Claude Code panel:

1. Type `/plugins` and open the **Marketplaces** tab.
2. Add `imightbemeteor/skychat-relay`.
3. On the **Plugins** tab, find `skychat`, click **Install** and choose **Install for you**.

## 3. Check that it worked

`claude plugin list` shows `skychat@skychat-relay` as enabled. Without a `claude` command, ask the user to check that `skychat` is on the **Plugins** tab as installed. If the install failed, show the user the error. Do not work around it.

## 4. Tell the user what is left

1. Install and enable the mod, if they have not: download **SkyChat Relay** from https://www.nexusmods.com/skyrimspecialedition/mods/204861, or the **SkyChat Relay** zip, not "Source code", from https://github.com/imightbemeteor/skychat-relay/releases/latest. It needs SKSE, Address Library and SKSE Menu Framework 3, each for the user's version of the game.
2. Start Skyrim and load a save.
3. Start a **new** Claude Code session. This one does not have the plugin yet.
4. Run `/skychat:connect` there, and answer any permission prompts in Claude Code. Choosing not to be asked again saves leaving the game later.
5. Click **Allow** in the game, then answer one more prompt in Claude Code if there is one.

If something goes wrong: https://github.com/imightbemeteor/skychat-relay/blob/main/docs/troubleshooting.md
