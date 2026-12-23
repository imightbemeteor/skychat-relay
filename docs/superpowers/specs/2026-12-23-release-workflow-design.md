# Release workflow: design

Approved by the user in conversation on 2026-12-23.

## Why

Testers should be able to download the mod from GitHub. The zip was made by hand on one PC.

## What it does

- Pushing a tag such as `v0.5.1` builds the DLL on GitHub, runs the C++ tests, makes the zip and puts it on a draft release. It fails first if the tag is not the project's version.
- The maintainer tries that zip in the game and publishes the draft.
- Run by hand, it makes the zip only, as an artifact of the run.
- `scripts/package.ps1 -Zip` makes the zip, on GitHub and on a PC alike.

## Approaches

- **A draft release for each tag (chosen).** `releases/latest` is what new users install, and GitHub cannot test in the game. It costs one click.
- A release published straight from the tag. It saves the click, but untested builds would go live.
- Only a build artifact. Artifacts expire, and downloading one needs a GitHub login.

## Not in this work

- Uploading to Nexus. The Nexus API can update a mod page but not create one, and there is no page yet. Later it can be a workflow that runs when a release is published.
- Running all of `scripts/check.ps1` on GitHub. That stays a step before the release.
- Caching the libraries vcpkg builds. A cache made for one tag cannot be used by the next.
