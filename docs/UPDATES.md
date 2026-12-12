# Updates

Syrax can tell you that a newer version exists and install it the way this copy was installed. Nothing is ever installed without a
click. Code: `darksister.update` in the framework (decisions and commands, no UI), `src/app/impl/updates.cpp` (status-bar chip, dialog,
`--check-update`, `--update`).

## What you see
From quiet to loud (ported from Daemon):
1. a **chip** at the right end of the status bar while an update waits (the version, then "Updating", then "Restart"). A version found
   earlier is shown from the first second, without the network;
2. a **toast** above the status bar, once per version (also across restarts), only after 4 s without typing or clicking; it leaves
   after 14 s (hovering keeps it). Buttons: Update, What's new;
3. a **panel** (click the chip, "What's new", or Help > Check for Updates...): what is new, how it will be installed, progress
   (Download, Verify, Install) with Cancel while downloading, Try again and Copy details after a failure, Restart now.

`Skip this version` hides it until a newer one appears. Help > "Check on Start" turns the check off; `SYRAX_NO_UPDATE_CHECK=1` does
too. "Restart now" asks about unsaved files, closes, and starts the new version; the project and open files come back.
`SYRAX_DEMO_UPDATE=panel|toast|chip|progress|installing|done|terminal|failed|checking|uptodate|manual` shows the design with made-up data.

## The check
On every start, 15 seconds in (6 when an update is already known), while the window has the keyboard, Syrax asks
`https://api.github.com/repos/fus0g/syrax/releases/latest` with a generic user agent (`syrax/<version>`). Only stable releases count.
The result and the skipped version are kept in `settings.txt`; nothing is sent anywhere. Development builds do not check by themselves.

## How it knows how it was installed
Every package carries `share/syrax/INSTALL_FORMAT` (written by `tools/package.sh`): deb, rpm, arch, slackware, void, tar, run,
appimage, snap, flatpak; Syrax's own container image writes `container`. Checks that win over the marker: `$APPIMAGE`, the program's path under
`/snap/`, `/flatpak/`, `/nix/store`, `/gnu/store` or `/opt/syrax`. Nix, Guix, Gentoo and Solus write `managed` into the marker
themselves. A CMake build directory means "source build". Running inside a container does not change anything: a package
installed in a toolbox or distrobox is updated with that container's package manager. Without any of that the format is unknown.
`syrax --check-update` prints what was detected.

## What happens per format
| Format | File | Install step | Password |
|---|---|---|---|
| deb | `syrax_<v>-1_amd64.deb` | `apt-get install -y <file>` | yes |
| rpm | `syrax-<v>-1.x86_64.rpm` | `dnf install -y` / `zypper --non-interactive install --allow-unsigned-rpm` / `rpm -U` (by distribution) | yes |
| Arch | `syrax-<v>-1-x86_64.pkg.tar.zst` | `pacman -U --noconfirm` | yes |
| Slackware | `syrax-<v>-x86_64-1_syrax.txz` | `upgradepkg --install-new` | yes |
| Void | `syrax-<v>_1.x86_64.xbps` | `xbps-rindex -a` then `xbps-install -y -u --repository=<dir> syrax` | yes |
| snap | `syrax_<v>_amd64.snap` | `snap install --dangerous --classic` | yes |
| Flatpak | `syrax-<v>-x86_64.flatpak` | `flatpak install -y --reinstall --user\|--system` | system installs only |
| AppImage | `Syrax-<v>-x86_64.AppImage` | the new file is written next to the old one and renamed over it; the old stays as `.old` | no |
| tarball / `.run` | `syrax-<v>-linux-x86_64.tar.xz` | unpacked, its `install.sh` copies over the old files for the same prefix | only for system prefixes |
| Nix, Guix, Gentoo, Solus, container, source | - | Syrax only tells you; "Open release page" | - |

Passwords: the system's graphical prompt (`pkexec`, polkit). Without `pkexec` the same command is typed into a terminal, where
you enter your password yourself; Syrax never sees it. The panel then shows the command with a Copy button. After installing: "Restart now" saves, quits and starts the new version; the project and open files come back.

## Safety
- Downloads come only from `https://github.com/fus0g/syrax/`; the file name must be the one `tools/package.sh` produces for the
  detected format; x86_64 only.
- The release must publish a SHA-256 digest for the file (GitHub does for every asset); a mismatch deletes the download.
- The file goes into `~/.cache/syrax/updates`, a folder that must be a real directory owned by you (it is refused otherwise); it is readable by everyone so the package manager can read it, but only you can write to it.
- Not done yet: signing the checksums, so a compromised GitHub account could publish a bad release (see KNOWN_ISSUES).

## Command line
`syrax --check-update` (exit 10: an update exists), `syrax --update [--yes]`. Exit codes: 0 up to date or updated, 3 this copy
cannot update itself, 4 the command needs a terminal, 1 error.

## Tested in CI
`.github/workflows/packages.yml` job `update-flow` installs each freshly built package in a container (Ubuntu, Debian, Fedora, Arch),
then runs `tools/test-update.sh`: the real `syrax --check-update` and `syrax --update --yes` as root against a fake newer release
(a `file://` folder). It proves the detection from the real marker, the file choice, the checksum and the distribution's own install
command (the package is the same one, so the version does not change). It may fail without blocking a release (`continue-on-error`).

## Testing without GitHub
`SYRAX_UPDATE_API=http://127.0.0.1:PORT/latest.json` replaces GitHub (and is the only other place downloads may come from). Serve a
fake release (a JSON like GitHub's, the files, correct `digest` fields) with `python3 -m http.server` and run the real binary
from a copy of a portable install (`bin/syrax` + `share/syrax/INSTALL_FORMAT` containing `tar`) or with `APPIMAGE=<copy>`:
the whole flow, including a wrong checksum and a download from another address, runs without root. `SYRAX_DEMO_UPDATE` shows the
design with fake data (docs/DEVELOPMENT.md).
