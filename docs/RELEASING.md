# Versioning and releases

Syrax follows [Semantic Versioning](https://semver.org): `MAJOR.MINOR.PATCH`.

- While `MAJOR` is 0 (now) the project is in initial development: any release may change behaviour. Bump **MINOR** for new
  features or notable changes, **PATCH** for bug fixes only. `1.0.0` means the core feature set is stable and the owner is happy to
  support it (daily-driver quality, no known data-loss bugs, Setup/debugger/search hand-tested).
- The version number lives in **one place**: `project(Syrax VERSION x.y.z ...)` in the top-level `CMakeLists.txt`. The build turns it
  into `SYRAX_VERSION` and `SYRAX_VERSION_FULL` (`syrax --version`). Builds from commits that are not tagged
  show `x.y.z+<git-hash>` (and `.dirty` with uncommitted changes).

## Committing and releasing are separate
- A fix or feature is one commit with an ordinary message (no version number in it) and a line under `[Unreleased]` in
  `CHANGELOG.md`. No version change, no tag. Pushing `master` only builds and tests.
- A release is made only when the owner asks for one, for everything collected under `[Unreleased]`. To try the packages without
  releasing, run the Packages workflow by hand.

## Cutting a release
1. Make sure `cmake --build build && ./build/syrax --version` is green and the working tree is clean.
2. Move the `[Unreleased]` notes in `CHANGELOG.md` under a new `## [x.y.z] - YYYY-MM-DD` heading.
3. Change the version in `CMakeLists.txt` (and the version badge of `README.md`, if there is one).
4. Commit with an ordinary message (for example "Update the version and changelog"), then `git tag -a vx.y.z -m "Syrax x.y.z"`
   (tag name = `v` + version).
5. Re-run CMake (`cmake -S . -B build`) and check `./build/syrax --version` prints `Syrax x.y.z` without a `+hash`.
6. Push the commit and the tag (`git push origin master vX.Y.Z`). **This publishes the release.**

## Packages
Releases are built on GitHub, not on a developer machine.

- `.github/workflows/ci.yml` builds and tests every push to `master` and every pull request.
- `.github/workflows/packages.yml` builds all packages. Run it from the Actions tab to try it; pushing a `vX.Y.Z` tag also
  **publishes** a GitHub release with the files and `SHA256SUMS` once the checks pass. Its message is the version's section of
  `CHANGELOG.md` (`tools/release-notes.sh X.Y.Z` prints it); the run fails if the tag, `CMakeLists.txt` and the changelog disagree.

| Format | Made by | Checked in CI |
|---|---|---|
| `.deb`, `.rpm`, Arch `.pkg.tar.zst`, `.tar.xz`, `.run`, AppImage, `.snap` (classic) | `tools/package.sh` | installed and started |
| Container image | `packaging/container/Containerfile` | built and started |
| Void `.xbps` | `packaging/void/build.sh` | installed and started |
| Flatpak bundle | `packaging/flatpak/build.sh` | built and installed, not started |
| Alpine `.apk` (source build, musl) | `packaging/alpine/` | **not available**: GCC 15.2 stops with an internal compiler error in `search.cpp`; opt-in job |
| Nix | `packaging/nix/package.nix` | built and started; allowed to fail |
| Slackware `.txz`, source tarball | `tools/package.sh` | no |
| Gentoo, Guix, Solus recipes (`*-recipes.tar.xz`) | templates in `packaging/` | no |

How it works: a Release build in `build-release/`, installed into `build-release/stage/usr`, stripped, with the GCC runtime linked in
(`SYRAX_STATIC_RUNTIME`) and the Wayland/xkbcommon libraries copied to `usr/lib/syrax` (RUNPATH `$ORIGIN/../lib/syrax`). The tree is relocatable. `src/app/compat.c`
redirects `sqrtf`/`acosf`/`atan2f` so the binary only needs **glibc >= 2.38**; `tools/check-glibc.sh` fails the build if a new
symbol breaks that. Vulkan and a GPU driver always come from the system.

The Flatpak starts Syrax on the host (`flatpak-spawn --host`) and the snap uses classic confinement, because an IDE must run the
system's compiler and tools; neither is a sandbox, and neither would be accepted by Flathub / the Snap Store without review.
The Gentoo, Guix and Solus recipes download from the GitHub release, so they work only once it is published.

The Void package drops the bundled Wayland and xkbcommon libraries and uses Void's, because Void has no `libffi.so.8`.

`tools/package.sh <format>` still works locally; `cmake --build build --target packages` calls it.

## The framework
Syrax downloads [darksister](https://github.com/fus0g/darksister) at configure time, at the tag named by `GIT_TAG` in `CMakeLists.txt`
(`v0.26.0`). **Push darksister and its tag before pushing a Syrax release that needs a newer one**, or the build on GitHub cannot
configure. A source tarball carries the framework in `third_party/darksister`, so it builds offline.

## Tectonic
The packages do not contain the TeX engine (`-DSYRAX_BUILD_TECTONIC=OFF`): the first run offers to download it (Tools > Check Tools...).
