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

struct Template {
    std::string name, category, description, body;
};
const std::vector<Template>& templates();

// A document skeleton for a new .tex file.
std::string newDocument(std::string_view title);

}  // namespace syrax::tex
