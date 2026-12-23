# Connect to the game without running the connect command in each session

_Parked: 2026-12-22_
_Type: idea_

## What I noticed

A tester on 0.3.3 finds it annoying to connect every session by hand, and would like something that listens on its own, pointed at the folder they use for that MO2 instance. We talked it through and decided no change is needed yet.

## References

- claude-plugin/commands/connect.md, claude-plugin/server/src/index.ts, relay.ts, watch.ts and owner.ts
- docs/superpowers/specs/2026-12-21-watcher-connection-design.md (why the first version's channel was replaced)
- `c614265`, which removed the first version's launcher, `scripts/chat-session.ps1`. It ran `claude --dangerously-load-development-channels server:gamechat` in a set project folder, with `-Resume` and `-Continue` options.
- https://code.claude.com/docs/en/plugins/components and https://code.claude.com/docs/en/plugins/manifest-reference (plugin monitors)
- https://code.claude.com/docs/en/headless and https://code.claude.com/docs/en/sessions (`claude -p`, resuming)
- https://claude.com/docs/plugins/platform-support (what Cowork loads)

## Notes

Two separate ideas came out of it:

1. **An open session connects by itself.** List the folders once; a session opened in one of them waits for the game in the background.
   - A plugin monitor (`monitors/monitors.json`) starts with the session and wakes Claude with what it prints. It needs no development-channel flag, but the docs say `experimental.monitors` may still change. Untested here, including in the VS Code panel.
   - The docs show no way to limit a monitor to certain folders, so the folder check would be ours.
   - The check that Skyrim serves the pipe, and Allow in the game, would stay. Listing the folder would replace typing the command as the session's side of the consent.
   - With several sessions open in a listed folder, the game could let the player pick one instead of showing a banner for each.
2. **Start a new session when none is connected**, in a default project folder: the modlist itself or a dev repo.
   - Closest to the first version, which also started its own session in a set folder. `claude -p` would avoid that version's warning.
   - With `claude -p`, anything needing approval is denied unless something answers it, and approvals are deliberately never given from the game.
   - Those sessions are left out of the session picker, though they can be resumed by id.
   - The user more often wants to join the game from a conversation already open.

The leaning was the first idea, with the second only if it is still missed.

- Open question: the tester uses Claude Cowork for the modlist and VS Code for other work. Which one do they connect to the game? Per the docs, Cowork does not read Claude Code's own setup; they did not say whether it has the Monitor tool or plugin monitors.
- Related: [easier setup](completed/2026-12-22-easiest-possible-setup.md) and [any LLM provider](2026-12-22-work-with-any-llm-provider.md).
