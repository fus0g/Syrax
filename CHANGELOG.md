# Changelog

All notable changes are listed here. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and the project
uses [Semantic Versioning](https://semver.org/). Each release's notes on GitHub are its section of this file.

## [Unreleased]

## [2.5.0] - 2026-12-15

### Fixed
- The View menu gave Ctrl+B for hiding the project sidebar; the key is Ctrl+Shift+B (Ctrl+B is bold).
- The welcome screen gave the same wrong key.

### Added
- **Recent projects on the welcome screen**: with no project open, the last five are listed there. Click to open, Shift+click for a new window, the X to drop one from the list; *Show all* opens the full list. Picking a folder with Ctrl+O is now called *Open Project* everywhere, and the Ctrl+Shift+P menu item, which shows the recent ones, is *Recent Projects*.
- **Touchpad gestures in the PDF** (Wayland): pinch to zoom around the pointer, moving the page with your fingers as you go; a two-finger flick keeps gliding until you tap. Two-finger scrolling in both directions works as before.
- **PDF full width**: close the editor with the X at the end of its tab strip, Ctrl+Alt+E, the button in the PDF's header, or the `<>` button in the activity bar. Problems and Log then sit under the PDF. Jumping to the source (Ctrl+click in the PDF), opening a file or Find brings the editor back. A new window always starts with it shown.

## [2.4.0] - 2026-12-13

### Added
- **Grammar check** with LanguageTool (ltex-ls-plus), an optional download in Tools > Check Tools (about 320 MB, Java included). It reads LaTeX, underlines grammar, punctuation and style in green, and offers fixes, "disable rule" and "hide this one" on right-click. It runs on your computer: nothing you write is sent anywhere. Spelling stays with Hunspell.
- **New windows**: File > New Window (Ctrl+Alt+N), Open Folder in New Window, *Open in New Window* on a folder in the tree, Shift+click on a recent project, and a New Window action on the launcher. Each window is its own process.
- Horizontal scrollbars in the editor (long lines) and in the PDF (zoomed in).
- The window is named after the project ("My Paper - Syrax") in the overview and task switcher.

### Fixed
- A document written for pdfLaTeX that uses Times (IEEEtran, `\usepackage{times}`) lost all bold and italic without a word. Problems now says so and gives the line to add.
- The IEEE template had this fault: its abstract was not bold.
- The text cursor now follows what you click. A search field (LaTeX help, project search, commit message, find bar) kept the keyboard after you clicked back into the source; with the find bar open, everything typed went into it.
- Project search did not run as you typed unless the folder was a git repository.
- Keys such as Tab and the arrows in a sidebar field no longer edit the source behind it.
- Ctrl+Shift+F with the PDF focused opened "Find in PDF" instead of the project search.
- Clicking a field of the find / replace bar puts the caret in it.
- Shift+wheel scrolls sideways only.
- Source Control: the fetch, pull and push buttons no longer cover the "Branches" tab in a narrow sidebar.

## [2.3.0] - 2026-12-13

### Added
- **File > New Project** (Ctrl+Shift+N): 21 templates in categories (resumes and CV, research papers for IEEE, ACM, Springer LNCS and Elsevier, thesis, reports, homework and notes, slides and a poster, letters, a book, a blank project), each shown with a picture of its first page. Choose a name and a folder; the project is created, opened and compiled.

### Changed
- New Project replaces "New from Template". With a project open, "Add as File" in the same window adds a template's main file to it.

## [2.2.0] - 2026-12-12

### Changed
- In the PDF, **double-click selects a word** and triple-click a paragraph; Shift+click extends a selection. Jumping to the source is **Ctrl+click** (or right-click > Jump to Source).

### Fixed
- Selecting and copying in a two-column PDF ran straight across both columns. Columns are now read one after the other.
- Copied text is running text: the lines of a paragraph are joined, words hyphenated at a line end are put back together, paragraphs are separated by an empty line, and ligatures ("fi", "ff") are ordinary letters.

## [2.1.2] - 2026-12-12

### Fixed
- An application-menu entry left by a copy run from a build folder or an archive kept hiding the installed package's entry (old program, old icon). The installed Syrax now removes the entry that copy wrote.

## [2.1.1] - 2026-12-12

### Fixed
- Installing an update failed with "The download address is not in the Syrax repository" in every release up to 2.1.0.

### Changed
- **Update notifications** are now Daemon's: a status-bar chip, a toast once per version, and a panel in the corner with what is new, the Download / Verify / Install steps, Cancel, Try again and Copy details, in place of the dialog. A found update is remembered between starts.
- "Restart now" asks about unsaved files and starts the new version after the window has closed.

## [2.1.0] - 2026-12-12

### Added
- **Working in the PDF**: drag to select text and copy it (Ctrl+C); highlight, underline or strike it out in four colours; draw a box; pin a note. Click a marking to recolour, comment or remove it; Ctrl+Z undoes; a list jumps to any of them.
- Markings are saved as you make them, in `.syrax/<name>.pdf.marks` beside the PDF, and follow their words when the document is compiled again.
- **Export Annotated PDF** writes `<name> (annotated).pdf` with the markings as ordinary PDF annotations (the first export downloads the `pdfpages` package).
- Go to page (click the page number), Fit Page, Open in PDF Viewer.

### Fixed
- Double-clicking the PDF to jump to the source did nothing.

## [2.0.1] - 2026-12-12

### Changed
- The PDF (and its SyncTeX file) of a document in a project is named after the project folder, not after the `.tex` file. A file opened on its own keeps its name.

### Fixed
- New File, New Folder, Rename and Delete in the file explorer's right-click menu did nothing.
- The name field for a new file or folder was invisible when no tab was open.
- Right-clicking empty space in the explorer acts on the project folder, not on the last selected file.

## [2.0.0] - 2026-12-10

### Added
- **A new look and a new base.** Syrax now runs on [darksister](https://github.com/fus0g/darksister) in the island design of Daemon: the PDF on the left, the editor in the middle, a sidebar on the right with an activity bar, the build output and problems below the editor. Same fonts and sizes as Daemon, peach accent, a golden dragon icon.
- **Sidebar views** from the activity bar: Files with the document Outline underneath (drag the divider to resize), project-wide Search and Replace (case, whole word, regex, include and exclude filters), Source Control (changes, history graph, branches, gutter marks in the editor, coloured names in the explorer) and Reference.
- **Searchable LaTeX help**: about 300 entries (bold, italic, headings, lists, math, tables, figures, references, page layout, macros, ...). Type a word, click an entry to insert its code with the cursor in the first braces. The symbol palette is in the same view.
- **Tools dialog** (Tools > Check Tools...): finds Tectonic, poppler, Hunspell and git and their versions. Tectonic is downloaded from its official releases with a verified checksum into Syrax's own folder; poppler, Hunspell and git are installed through your package manager with a graphical password prompt, or you copy the command.
- **Updates**: Syrax checks GitHub for a newer release a few seconds after it starts and every six hours (Help > Check for Updates..., or switch it off there). A chip appears in the status bar; the dialog shows what is new and installs the release the way this copy was installed (deb, rpm, Arch, Slackware, Void, snap, Flatpak, AppImage, portable archive). Nothing is installed without a click, and a download is refused unless the release publishes its SHA-256. `syrax --check-update` and `syrax --update [--yes]` do the same in a terminal.
- **Auto compile** compiles whenever a file is saved (Ctrl+S or autosave).
- The last project and the open files come back at the next start. The window opens maximized.
- Scrollbars of the sidebar lists, the PDF viewer and the bottom panel can be dragged.
- Release packages for every common distribution: `.deb`, `.rpm`, Arch, Slackware, Void, AppImage, snap, Flatpak, a portable `.tar.xz` and `.run` installer, a container image and recipes for Nix, Guix, Gentoo and Solus, all built and checked by GitHub Actions.

### Changed
- The program is named `syrax` (it was `Syrax`).
- The PDF view re-renders only when a resize has settled, so resizing the PDF no longer stutters.

### Fixed
- Scrolling a very large file no longer waits for the spell checker on every new line.
