# Syrax

An offline LaTeX editor for Linux, built on [darksister](../darksister) (C++23 modules, Wayland/X11, Vulkan) in the island design language of Daemon. The [Tectonic](https://tectonic-typesetting.github.io/) engine is compiled from source alongside it.

## Features
- Project tree, tabs, syntax highlighting for LaTeX and BibTeX, minimap, find/replace, go to line.
- Smart editing: `\begin{x}` writes `\end{x}`, `\item` continues lists, completion for commands, environments, `\cite{}` keys and `\ref{}` labels.
- Compile with Ctrl+Enter (or Auto); problems panel and live log; squiggles under the offending lines.
- PDF preview (poppler tools) with two-way SyncTeX: Ctrl+Alt+J jumps to the PDF, double-click in the PDF jumps to the source.
- Templates, file operations, client-side window decorations.

Press F1 in the app for every shortcut.

## Build
Needs GCC 15+ with `import std`, CMake 4.3+, Ninja, Vulkan SDK, Wayland/X11 and xkbcommon development packages, cargo (for Tectonic) and poppler-utils at run time.

```
cmake -S . -B build -G Ninja
ninja -C build
build/Syrax [folder-or-file ...]
```

darksister is taken from `../darksister` when present, otherwise fetched. `-DSYRAX_BUILD_TECTONIC=OFF` skips building the engine (a `tectonic` on `PATH` is used instead).

Headless check: `build/Syrax --screenshot out.png [--size WxH] [--script compile,wait,problems] folder`.

Linux only. MIT licensed.
