# Third-party notices

Syrax itself is MIT-licensed (`LICENSE`). Third-party material it uses or ships:

| Path | What | Licence |
|---|---|---|
| `third_party/fonts/JetBrainsMonoNerdFontMono-Regular.ttf` | JetBrains Mono, patched by Nerd Fonts | OFL-1.1 (`third_party/fonts/licenses`) |
| `third_party/fonts/SymbolsNerdFontMono-Regular.ttf` | Nerd Fonts symbols | MIT / OFL-1.1 (`third_party/fonts/licenses`) |

The window and renderer framework, [darksister](https://github.com/fus0g/darksister) (MIT), is a separate project that CMake downloads at
configure time. It bundles stb_truetype and stb_image (public domain / MIT), NanoSVG (zlib), the Material Design Icons font (Apache-2.0)
and Wayland protocol XMLs (MIT-style); its own `THIRD_PARTY_NOTICES.md` lists them with their licence texts. The release packages ship
`materialdesignicons.ttf` with its licence (`share/doc/syrax/LICENSE-materialdesignicons.txt`).

Not bundled, used at run time as system components: Wayland, xkbcommon, Vulkan loader, poppler (`pdftoppm`, `pdfinfo`, `pdftotext`),
hunspell and git. The Tectonic TeX engine (MIT) is downloaded by the Tools dialog from its official GitHub releases into the user's data
folder; it is not part of the packages.

## Libraries bundled inside release packages
Packages have `libstdc++` and `libgcc` linked into the executable (GPL-3.0-or-later WITH GCC-exception-3.1, GCC Runtime Library Exception).
`tools/package.sh` ships `libwayland-client`, `libwayland-cursor` (MIT) and `libxkbcommon` (MIT-style) next to the program
(`<prefix>/lib/syrax`), unmodified, from the build machine. Their licence texts are in the originating distribution packages.
