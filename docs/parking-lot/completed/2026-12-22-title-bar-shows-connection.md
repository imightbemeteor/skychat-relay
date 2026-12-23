# The title bar says "SkyChat Relay" and who is connected

_Parked: 2026-12-22_
_Type: enhancement_

## What I noticed

The window's title is only "SkyChat". It could carry the full name, "SkyChat Relay", as the repo does, and show whether a session is connected and which one. The `no session connected` banner would then only repeat it.

```text
SkyChat Relay | Disconnected
SkyChat Relay | my-mod "Fix the quest marker"
```

## References

- plugin/src/Window.cpp (`kTitle`, the `im::Begin` call that uses it, `ShowsBanner`)
- plugin/src/ChatModel.cpp and ChatModel.h (`Snapshot` sets `no session connected`; `ConnectedLocked`; `kAckTimeoutMs`; `Send`)
- plugin/src/LinkGate.h (keeps the name of the allowed session)
- claude-plugin/server/src/session-name.ts (how the name is made, at most 60 bytes)
- README.md, "Status banner"
- Pull request #6 and docs/superpowers/specs/2026-12-22-skychat-rename-design.md (the rename to SkyChat)

## Notes

The user's words: "i think the window title should show "SkyChat Relay" too. maybe that tab name becomes part of the window title? perhaps the title bar can show some of the state?" Then: "do we still need that "no session connected" banner with this display?"

Proposed in the conversation. The user parked it to finish the repo rename first, and had not objected to any of it:

- **Connected:** show the same name as the Allow request, the folder plus the tab name. The folder tells similar tabs apart and stands in when a tab has no name yet. The name is read at connect, so renaming the tab later shows only after reconnecting.
- **Disconnected:** the same rule as the banner has today: no session is allowed, or the allowed one has been silent for 10 seconds. It also shows while a first session waits for Allow.
- **Drop the `no session connected` banner.** The title bar shows in both typing and watching.
- **Mark a message sent while disconnected "not delivered" at once,** with Resend as now. Today it says "sending" for 15 seconds, and the banner is the only earlier warning. A late acknowledgement already turns "not delivered" into delivered.
- **Keep the other two banners,** `session is not listening` and `no reply yet; check Claude Code`. Both mean a session is connected but needs attention, which the title does not say. "Claude is working" stays in the working line.
- **ImGui treats `##` and `###` in a title as codes.** A changing title needs a fixed window ID (`###SkyChat`), and a tab name that contains `##` must not cut the title short or change the ID. Worth tests.
- **"SkyChat Relay" as the mod's full name** wherever people read it: the window, the README, SETUP.md, the mod page ("SkyChat Relay - In-Game AI Agent Chat"), the MO2 folder and the zip. The DLL, INI, log and pipe stay `SkyChat`, and the commands stay `/skychat:...`. This changes the mod folder's name once more, so it is best done before anyone else installs the mod.
- Thought of as its own pull request, version 0.4.1.
- Related: [agent profiles](../2026-12-22-agent-profiles.md), which could later supply the name and look of the connected agent.

## Resolution

Built in 0.4.1 as proposed, on 2026-12-22, and tested in the game (NS3 PBR). Control characters in a session's name also become spaces in the title, since a NUL would have changed the window's ID. Resend is still offered while disconnected, where it only adds another "not delivered" message.
