# Parking lot

Things noticed mid-task that there was no time to look into right then: a thought, a symptom, a known improvement, an open question. One file per item, named `YYYY-MM-DD-<slug>.md`, captured with `/park` from any session. The file holds what the moment had (what was noticed, why it seemed to matter, references, notes), enough to pick it up five minutes or five weeks later. Not plans, not specs. When an item becomes work it gets a plan or spec elsewhere and the item links to it.

Each item may carry a type, set when it's obvious at capture, at pickup when it becomes clear, or never. A missing type means "not looked at yet" and shows as a dash in the table. Four values, each named by what's still missing:

- `idea`: whether we want it. A new capability or a proposal; closes as a spec or rejected.
- `enhancement`: when. A change to something that exists, known in shape; closes as a commit.
- `bug`: why, or when. Something is wrong, cause known or not; closes as a commit or a ticket.
- `question`: which. A decision or open question whose answer picks the route; closes with the answer in its Resolution, often spawning another item.

This folder holds only open items. Once one is built or answered, add a `## Resolution` section (what happened, with the commit, spec or ticket) and move the file to `completed/`. If it's dropped, add a one-line reason and move it to `rejected/`. Then take it out of the table and fix any relative links the move broke.

| Item | Type | Parked | Pick up when |
|---|---|---|---|
| [Make setup as easy as possible for people](2026-12-22-easiest-possible-setup.md) (fewer manual steps, a ready-made zip) | enhancement | 2026-12-22 | after the in-game test, before handing it to testers |
| [The character may walk instead of run after opening the chat](2026-12-22-shift-stuck-after-opening.md) (Shift+F10 hides the release of Shift from the game) | bug | 2026-12-22 | the next in-game test, which decides whether it is real |
| [Make the mod work with any LLM provider](2026-12-22-work-with-any-llm-provider.md) (a shared core, with LLM-specific extras on top) | idea | 2026-12-22 | 0.3.0 is merged, and before the setup is reworked |
| [Slash commands could work in the in-game chat window](2026-12-22-slash-commands-in-chat-window.md) (allow some, or make some for the relay, such as `/exit`) | idea | 2026-12-22 |  |
| [Connect to the game without running the connect command in each session](2026-12-22-connect-without-the-command.md) (open sessions connect by themselves, or the game starts one) | idea | 2026-12-22 | more testers ask for it, or the setup is reworked |
| [Give each type of agent its own profile](2026-12-22-agent-profiles.md) (look, feel and name per agent, customized or made by the agent) | idea | 2026-12-22 | a second agent is being added, or texts such as "Claude is working" are reworked |
| [The title bar says "SkyChat Relay" and who is connected](2026-12-22-title-bar-shows-connection.md) (replaces the `no session connected` banner; also the full name of the mod) | enhancement | 2026-12-22 | the repo rename is finished, and before anyone else installs the mod |
