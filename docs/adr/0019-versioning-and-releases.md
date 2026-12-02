# 0019. Versioning and releases: one version in CMake, released by CI from a tag

- **Status:** Accepted
- **Date:** 2026-12-02

## Context

The project now has releases (`v0.2.0`, the full simulation), and the car stage will run on a Raspberry Pi where nobody watches the build. It must be possible to tell which version a running program is, and a release must contain exactly what was built and tested, not a build from someone's machine.

## Decision

- **One source of the version:** `project(central_vehicle_computer VERSION x.y.z)` in the top-level `CMakeLists.txt`. CMake writes it into the generated header `app/version.hpp` (from `cmake/version.hpp.in`), so it cannot drift from the build.
- **Semantic versioning.** Before `1.0.0`: MINOR for a new phase or a new capability of the system (new requirements, a new ICD minor version), PATCH for fixes and for changes that do not change the system's behaviour, such as build and release tooling. `1.0.0` is the first version run in the car.
- **Every program prints its version** with `--version` as its only argument (`apps/common/version_option.hpp`), and exits.
- **Releases are made by CI, from an annotated tag** `v<version>` on `main`. The release workflow (`.github/workflows/release.yml`) builds the tagged commit in Release with warnings as errors, checks that the tag matches the version built into the programs, runs the unit tests and the smoke test on `vcan0`, packages the programs with CPack as a `.tar.gz` with a SHA-256 checksum, and attaches both to the tag's GitHub release, creating the release if it does not exist.
- To release: change the version in `project()` in a pull request, merge it, then tag `main` and push the tag ([development setup](../development-setup.md#making-a-release)).

The smoke test also runs in the regular CI on every pull request, on the Release build, since CI already sets up `vcan0` for the SocketCAN tests.

## Alternatives considered

- **The version from `git describe` at configure time.** It also names commits between releases, but it is taken when CMake configures, not when it builds, so an incremental build can carry a stale commit; and a build from a source archive has no Git history.
- **A lightweight tag, or a release made by hand.** A lightweight tag has no author, date or message; a package built on a developer's machine is not the build that CI tested.
- **Tools that pick the version from commit messages (release-please, semantic-release).** They need a commit message convention the project does not use; for a few releases a version set by hand in one place is enough.

## Consequences

- A running program, and the package's file name, say which version it is.
- A tag that does not match `project()` fails the release instead of publishing a wrongly named package.
- The package is built on Ubuntu 24.04 for x86-64: it runs the simulation on a PC. A package for the Raspberry Pi (arm64, built against the glibc of Raspberry Pi OS) is still to be added; until then the Pi builds from source.
- `v0.2.0` was tagged before this decision and has no package; the first release made this way is `v0.2.1`.
