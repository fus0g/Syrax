# Syrax

An offline LaTeX editor for Linux, built on [darksister](../darksister) (C++23 modules, Wayland/X11, Vulkan) in the island design language of Daemon. The [Tectonic](https://tectonic-typesetting.github.io/) TeX engine is downloaded on first use (or compiled alongside it when building from source with cargo).

## Features
- Project tree, tabs, syntax highlighting for LaTeX and BibTeX, minimap, find/replace, go to line.
- Smart editing: `\begin{x}` writes `\end{x}`, `\item` continues lists, completion for commands, environments, `\cite{}` keys and `\ref{}` labels.
- Compile with Ctrl+Enter (or Auto); problems panel and live log; squiggles under the offending lines.
- PDF preview (poppler tools) with two-way SyncTeX: Ctrl+Alt+J jumps to the PDF, Ctrl+click in the PDF jumps to the source.
- Sidebar with Files, Outline (sections, figures, tables) and a Symbols palette (Greek, operators, relations, arrows, ...).
- Document checks as you type: unmatched `\begin`/`\end`, braces and `$`, undefined `\ref` / `\cite`, duplicate labels. Word count.
- Formatting shortcuts (bold, italic, underline, math), table and figure wizards, list snippets.
- Spell checking through hunspell (squiggles, right-click suggestions, personal dictionary, language switch).
- Find in files, find in the PDF, export the project as a ZIP, remove auxiliary files.
- Title bar as in Daemon: the logo slides out the menu bar, a compile toolbar with tooltips, a status readout and a close button.
- Recent projects and files (File > Open Project, Ctrl+Shift+P) and autosave (Tools menu: on/off and every 5 s to 5 min).
- Grammar, punctuation and style checking with [LanguageTool](https://languagetool.org), run on your computer by [ltex-ls-plus](https://github.com/ltex-plus/ltex-ls-plus), which reads LaTeX. Download it once from Tools > Check Tools (about 320 MB, Java included); findings are underlined in green and fixed from the right-click menu. Spelling stays with Hunspell. Your text is never sent anywhere.
- New windows (Ctrl+Alt+N), each its own process.
- New Project (Ctrl+Shift+N): resumes, research papers (IEEE, ACM, LNCS, Elsevier), thesis, reports, slides, poster, letters and more, each with a preview of its first page. A template is a folder under `templates/` with a `template.txt`; `tools/render-templates.sh` compiles them and renders the previews.
- File operations, client-side window decorations.

Not included: real-time collaboration, comments and track changes, history on a server, grammar checking servers, Git/Zotero integrations, AI features, and code folding.

Press F1 in the app for every shortcut.

## Install
Every release on the [releases page](https://github.com/fus0g/syrax/releases) has the packages below; `SHA256SUMS` lists their checksums.

| Distribution | File |
|---|---|
| Ubuntu, Debian, Mint, Pop!_OS | `syrax_<version>-1_amd64.deb` (`sudo apt install ./syrax_*.deb`) |
| Fedora, RHEL, openSUSE | `syrax-<version>-1.x86_64.rpm` (`sudo dnf install ./syrax-*.rpm`) |
| Arch, Manjaro | `syrax-<version>-1-x86_64.pkg.tar.zst` (`sudo pacman -U ...`) |
| Slackware | `syrax-<version>-x86_64-1_syrax.txz` |
| Void | `syrax-<version>_1.x86_64.xbps` |
| Any | `Syrax-<version>-x86_64.AppImage`, `syrax-<version>-linux-x86_64.tar.xz`, `syrax-<version>-x86_64.run` (`sh syrax-*.run ~/.local`), a snap, a Flatpak bundle, a container image |
| Nix, Guix, Gentoo, Solus | recipes in `syrax-<version>-recipes.tar.xz` |

The packages need glibc 2.38 or newer and a Vulkan driver. The first start offers to download the Tectonic TeX engine and to install
poppler (PDF preview), Hunspell (spelling) and git (Tools > Check Tools...). Syrax checks for new releases and can install them itself
(`docs/UPDATES.md`; `syrax --check-update`, `syrax --update`). How releases are made: `docs/RELEASING.md`.

## Build
Needs GCC 15+ with `import std`, CMake 4.3+, Ninja, Vulkan SDK, Wayland/X11 and xkbcommon development packages, cargo (for Tectonic) and poppler-utils at run time.

```
cmake -S . -B build -G Ninja
ninja -C build
build/syrax [folder-or-file ...]
```

darksister is taken from `../darksister` when present, otherwise fetched. `-DSYRAX_BUILD_TECTONIC=OFF` skips building the engine (a `tectonic` on `PATH` is used instead).

Headless check: `build/Syrax --screenshot out.png [--size WxH] [--script compile,wait,problems] folder`.

Linux only. MIT licensed.
