// SPDX-License-Identifier: MIT
// syrax.tex - what Syrax knows about LaTeX: reading a TeX engine's log into diagnostics, the snippets offered while typing,
// scanning a document for labels and a .bib file for citation keys, and the starter templates.
export module syrax.tex;
import std;

export namespace syrax::tex {

enum class Severity { Error, Warning, Info };

struct Diagnostic {
    Severity severity = Severity::Error;
    std::string message, file;
    int line = -1;            // 1-based; -1 when the log does not say
    std::string snippet;      // the source text the engine showed
    std::string suggestion;   // a hint on how to fix it
};

// The errors and warnings in the output of a TeX run.
std::vector<Diagnostic> parseLog(std::string_view log);

struct Snippet {
    std::string label;    // what is shown and matched: "\\begin{equation}"
    std::string insert;   // what is typed; a `{}` or `[]` pair marks the place for the cursor
    std::string detail;   // a few words: "environment", "math", ...
};

// The built-in commands and environments.
const std::vector<Snippet>& snippets();
// Keys of \label{...} in a document, and of the entries of a .bib file.
std::vector<std::string> scanLabels(std::string_view text);
std::vector<std::string> scanBibKeys(std::string_view bib);
// The \bibliography{...} / \addbibresource{...} files a document names (without extension handling).
std::vector<std::string> scanBibFiles(std::string_view text);

// A starting point for a project: a folder holding template.txt (name, category, order, description), preview.png (page one)
// and the files a new project gets.
struct Template {
    std::string id, name, category, description, dir;
    int order = 1000;
};
// The templates in the folders under `dir`, by order then name. Folders without a template.txt or a main.tex are skipped.
std::vector<Template> loadTemplates(const std::string& dir);
// The files a project made from `t` gets, relative to its folder.
std::vector<std::string> templateFiles(const Template& t);
// Makes the folder `dest` (new or empty) from the template. Returns why it could not, or an empty string.
std::string createProject(const Template& t, const std::string& dest);

// A document skeleton for a new .tex file.
std::string newDocument(std::string_view title);

}  // namespace syrax::tex
