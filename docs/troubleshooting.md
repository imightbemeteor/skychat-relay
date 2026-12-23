# Troubleshooting and updating

## Something is wrong

| What you see | What to do |
| --- | --- |
| `/skychat:connect` is missing | Start a new Claude Code session: one that was open before the install does not have the plugin. If it is still missing, run `claude plugin list` and look for `skychat@skychat-relay`, enabled. In the VS Code panel, type `/plugins` and look for `skychat` on the **Plugins** tab. If it is not there, install it again as the [README](../README.md) says. |
| `/skychat:connect` is there, but `/mcp` does not list `plugin:skychat:link` as connected | The link server did not start. Check that `node --version` is 22.18 or newer. If not, install [Node.js](https://nodejs.org/) and restart VS Code or the terminal so that it finds it. Then start a new session. If it still fails, open the server in `/mcp` to see the error. |
| Claude Code asks for permission | Answer in Claude Code. The first connect asks for the plugin's tools and for the watcher, and you can choose not to be asked again. The watcher's prompt may come back after an update. |
| No window on Shift+F10 | Look in `skse64.log` for `SkyChat.dll`. If it is not there, the game did not load the mod: check that it is enabled. Then look in `SkyChat.log`. `SKSE Menu Framework not found` means it is missing, and `lacks export(s)` means it is too old. |
| The window does not open when a session connects | On the main menu, on a loading screen or while a text box is in use, you get a notice on the screen instead. Press Shift+F10, but close the console or text box first: the hotkey does nothing while one is open. If there is no notice either, check in Claude Code that the connect worked. |
| The session says the game was not found | It looked for 60 seconds. Start the game and connect again. If the game is running, look for `Not active` in `SkyChat.log`. |
| The session says `not-the-game` | It could not confirm that Skyrim is at the other end, so it sent nothing. The message names the program that is, or says why the check failed. Close that program, restart the game and connect again. |
| `Not active: the pipe name is in use` in `SkyChat.log` | Another program held the chat's pipe when the game started. Close it (it may be a second copy of the game) and restart the game. |
| The title says `Disconnected`, or a message is `not delivered` | No session is connected, or it has stopped answering. Connect, click Allow, then click Resend on the message. |
| Letters show as `?` | The window's fonts have only [Latin-1 characters](development.md#messages-and-replies), so Cyrillic, Chinese, some Polish letters and the like do not show. A reply in Claude Code still has them. |
| The window is in an odd place or size | Close the game and delete `SkyChat.window.ini`. The window is centred again, and the text size is reset. |
| The text is too small or too large | Press Ctrl+Up or Ctrl+Down while typing. For an exact size, close the game and change `FontPercent` in `SkyChat.window.ini`. |

## Status messages

| Status | What it means |
| --- | --- |
| `Claude is working` | Claude has your message and has not finished. |
| `no reply yet; check Claude Code` | Five minutes without a reply. Claude is often waiting for a permission answer in Claude Code. |
| `session is not listening` | The session is connected, but its watcher has been stopped for 10 seconds. Ask the session to start watching again. Messages you send meanwhile are kept and answered then. Disconnecting drops them, though the window still says "sent to session". |

With no status showing, a connected session is ready.

## Other mods' keys

- **Shift+Enter** opens the Effects 11 editor of Community Shaders, but not while you type in the chat. ENB uses it too, and has not been tested with the chat. If ENB's menu opens, use Ctrl+Enter to add a line.
- **F10** without Shift is Community Shaders' performance overlay. The chat closes when you let go of the key, so that closing it does not turn the overlay on.
- **Wheeler:** a wheel that is already open stays on screen while you type, and its key does not close it until you stop.
- If Shift+F10 clashes with another mod, change the key in `SKSE/Plugins/SkyChat.ini` in the mod's folder and restart the game.

## Updating

1. Update the plugin, then start a new session:
   - In a terminal, run these two, in this order. Running the install command again does not update it.

     ```text
     claude plugin marketplace update skychat-relay
     claude plugin update skychat@skychat-relay
     ```

   - In the VS Code panel, type `/plugins` and refresh `skychat-relay` on the **Marketplaces** tab. Then uninstall `skychat` on the **Plugins** tab and install it again.

   Claude Code does not update plugins from other marketplaces by itself unless you turn that on: in a terminal session, run `/plugin`, open the **Marketplaces** tab and select `skychat-relay`.
2. Close Skyrim and install the matching zip over the mod. This resets `SkyChat.ini`, so note a changed hotkey first. To compare, `claude plugin list` shows the plugin's version, and `SkyChat.log` has a line `SkyChat <version> loaded` for the mod's.

## Logs

`SkyChat.log` and `SkyChat.window.ini` are in the SKSE log folder, next to `skse64.log`: `Documents\My Games\Skyrim Special Edition\SKSE`. OneDrive may have moved `Documents`. `skse64.log` also names your game version.
