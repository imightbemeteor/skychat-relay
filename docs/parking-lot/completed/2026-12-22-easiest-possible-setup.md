# Make setup as easy as possible for people

_Parked: 2026-12-22_
_Type: enhancement_

## What I noticed

Setting this up on another PC takes several manual steps, some of them unfamiliar (such as running scripts with `-ExecutionPolicy Bypass`). The setup should be as easy as possible for people, testers first.

## References

- SETUP.md
- scripts/package.ps1, scripts/build-plugin.ps1
- claude-plugin/server/src/owner.ps1, run by claude-plugin/server/src/owner.ts
- `powershell -NoProfile -ExecutionPolicy Bypass -File scripts/package.ps1`

## Notes

- The user's words: "basically i want the setup to be as easy as possible for people".
- What a person has to do today: have Node 22.18 or newer, run `npm install` in `claude-plugin/server`, load the plugin by its absolute path, edit allow rules by hand, and install the mod in the game.
- Thought so far: hand out the packaged zip, so nobody but the developer runs the build or package scripts.
- The link server also uses `-ExecutionPolicy Bypass`, to run `owner.ps1` on each connect. Nobody types that one, but it may need explaining, or a line in the README's Security section.

## Resolution

Built to [the design for the short README and one-command setup](../../superpowers/specs/2026-12-23-public-readme-design.md) (2026-12-23).

- No `npm install`, plugin path or hand-edited allow rules any more.
- The mod comes as a zip from a GitHub release. People outside can get it only once the repo is public.
- Node is still needed, and the agent checks for it.
- The mod is still installed by hand in the mod manager.
- The `-ExecutionPolicy Bypass` question is answered under [Security in full](../../development.md#security-in-full).
