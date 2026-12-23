# Make the release build on GitHub faster

_Parked: 2026-12-23_
_Type: enhancement_

## What I noticed

The first trial of the release workflow took 47 minutes, nearly all of it in the "Build and test" step. vcpkg compiles CommonLibSSE NG and every other library from scratch on each run, although they rarely change.

## References

- `.github/workflows/release.yml`
- [The release workflow design](../superpowers/specs/2026-12-23-release-workflow-design.md), which left caching out
- The trial run: https://github.com/imightbemeteor/skychat-relay/actions/runs/51409412638
- PR #11

## Notes

- The user: "wow 47 min to build? can that be improved? maybe a todo for later?"
- Likely shape: keep vcpkg's compiled packages in a GitHub Actions cache between runs, so that only our own code is built.
- The catch: a cache made by a run on one tag cannot be read by a run on another. A run on `main` can fill it for all of them.
- The trial ran while the repo was private. GitHub gives public repos larger machines, so check the time again after going public.
- Updated dependencies: vcpkg identifies each compiled package by a hash of its version, build files, settings and compiler, so it never uses an outdated one. GitHub never overwrites a saved cache, so its key must change with `plugin/vcpkg.json`, `plugin/cmake/ports/` and the compiler. Otherwise the rebuilt packages are not saved.
- GitHub deletes a cache that nobody has used for 7 days (the default), so releases further apart than that would be slow again unless something refreshes it.
- Another place to keep the compiled packages: vcpkg can also use a NuGet feed, which GitHub Packages offers. The 7-day limit is for Actions caches, so it should not apply there. Not checked.
