// SPDX-License-Identifier: MIT
// syrax.analysis - what can be learned about a LaTeX source without running the engine: the outline, mistakes the
// engine would only report after a compile (or not at all), word counts, and the generators behind the insert wizards.
export module syrax.analysis;
import std;
import syrax.tex;

export namespace syrax::analysis {

struct OutlineItem {
    enum class Kind { Part, Chapter, Section, Subsection, Subsubsection, Paragraph, Figure, Table } kind = Kind::Section;
    int level = 0;        // 0 part .. 5 paragraph; figures and tables sit one below the section they are in
    std::string title;
    int line = 0;         // 0-based
};
std::vector<OutlineItem> scanOutline(std::string_view text);

// Problems found by reading the source: environments that do not match, unbalanced braces and `$`, references and
// citations that nothing defines, labels defined twice. `labels` and `bibKeys` are what the whole project defines.
struct LintContext {
    std::string file;
    const std::vector<std::string>* labels = nullptr;
    const std::vector<std::string>* bibKeys = nullptr;
    bool checkRefs = true;
};
std::vector<tex::Diagnostic> lint(std::string_view text, const LintContext& ctx);

struct WordStats {
    int words = 0, headingWords = 0, captionWords = 0, inlineMath = 0, displayMath = 0, characters = 0, figures = 0, tables = 0;
    int total() const { return words + headingWords + captionWords; }
};
WordStats countWords(std::string_view text);

struct Symbol {
    std::string command;   // "\\alpha"
    std::string glyph;     // what it looks like, as UTF-8
    std::string note;      // "needs amssymb"
};
struct SymbolGroup {
    std::string name;
    std::vector<Symbol> symbols;
};
const std::vector<SymbolGroup>& symbolGroups();

struct TableSpec {
    int rows = 3, cols = 3;
    bool header = true, borders = true, centered = true, floating = true;
    std::string caption, label;
};
std::string makeTable(const TableSpec& t);

struct FigureSpec {
    std::string file, caption, label;
    int widthPercent = 80;
};
std::string makeFigure(const FigureSpec& f);

}  // namespace syrax::analysis
