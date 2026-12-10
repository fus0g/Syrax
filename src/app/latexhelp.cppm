// SPDX-License-Identifier: MIT
// syrax.latexhelp - a searchable LaTeX reference: every entry has a title, the code it inserts (‸ marks where the cursor lands), a
// one-line explanation and search keywords. The table below is plain text so it is easy to extend:
//   "# Category" starts a group; "title ¦ code ¦ description ¦ keywords" is an entry; ¶ in the code is a line break.
export module syrax.latexhelp;
import std;

export namespace syrax::help {

struct Entry {
    std::string category, title, code, description, keywords;
};

// All entries in table order.
const std::vector<Entry>& entries();
// The code to insert: ¶ turned into line breaks, the cursor mark ‸ turned into \x01 (what App::insertSnippet understands).
std::string insertion(const Entry& e);
// Entries matching every word of `query` (title, description, keywords, code, category), best matches first. Empty query: everything.
std::vector<int> search(std::string_view query);

}  // namespace syrax::help

namespace syrax::help {
namespace {

constexpr std::string_view kTable = R"HELP(
# Document
Document class ¦ \documentclass[11pt,a4paper]{article}‸ ¦ Choose the kind of document: article, report, book, beamer, letter ¦ class article report book beamer memoir koma
Document body ¦ \begin{document}¶‸¶\end{document} ¦ Everything that appears in the output goes between these ¦ begin end body
Use a package ¦ \usepackage{‸} ¦ Load a package; options go in [ ] ¦ package preamble import
Title, author, date ¦ \title{‸}¶\author{}¶\date{\today} ¦ Set the title block data in the preamble ¦ title page author date
Make the title ¦ \maketitle ¦ Print the title block at this point ¦ title
Abstract ¦ \begin{abstract}¶‸¶\end{abstract} ¦ A short summary under the title ¦ summary
Table of contents ¦ \tableofcontents ¦ Print the contents list (compile twice) ¦ toc contents
List of figures ¦ \listoffigures ¦ Print the list of figures ¦ lof
List of tables ¦ \listoftables ¦ Print the list of tables ¦ lot
Include a file ¦ \input{‸} ¦ Insert the text of another .tex file here ¦ include split chapters
Include a chapter file ¦ \include{‸} ¦ Insert a file on a new page, with its own .aux ¦ chapter split
Include only some files ¦ \includeonly{‸} ¦ Compile only the listed \include files ¦ draft
Comment out a line ¦ % ‸ ¦ Everything after % on a line is ignored ¦ comment
Comment block ¦ \begin{comment}¶‸¶\end{comment} ¦ Ignore a whole block (needs the comment package) ¦ comment block
New page ¦ \newpage ¦ Start a new page ¦ page break
Clear page ¦ \clearpage ¦ New page and flush all pending floats ¦ page break floats
Two-column layout ¦ \twocolumn ¦ Switch to two columns (or use the multicol package) ¦ columns
Appendix ¦ \appendix ¦ Following sections become appendices A, B, … ¦ appendices
Index entry ¦ \index{‸} ¦ Add an entry to the index (needs makeidx) ¦ index
Print the index ¦ \printindex ¦ Print the index ¦ index makeidx
Document font encoding ¦ \usepackage[T1]{fontenc}¶\usepackage[utf8]{inputenc} ¦ Proper accents and UTF-8 input (pdfLaTeX) ¦ encoding unicode utf8 t1
Language ¦ \usepackage[english]{babel} ¦ Hyphenation and names such as "Chapter" for a language ¦ babel language hyphenation
# Sections
Part ¦ \part{‸} ¦ Highest level division (book, report, article) ¦ heading part
Chapter ¦ \chapter{‸} ¦ Chapter heading (report, book) ¦ heading
Section ¦ \section{‸} ¦ Section heading ¦ heading title
Subsection ¦ \subsection{‸} ¦ Subsection heading ¦ heading
Subsubsection ¦ \subsubsection{‸} ¦ Third level heading ¦ heading
Paragraph heading ¦ \paragraph{‸} ¦ A run-in heading ¦ heading
Unnumbered section ¦ \section*{‸} ¦ A heading without a number and not in the contents ¦ heading star
Short title for contents ¦ \section[Short]{Long title} ¦ Use a shorter title in the contents and headers ¦ heading toc
Heading in the contents only ¦ \addcontentsline{toc}{section}{‸} ¦ Add a line to the table of contents by hand ¦ toc
Change heading style ¦ \usepackage{titlesec}¶\titleformat{\section}{\Large\bfseries}{\thesection}{1em}{} ¦ Redesign headings (titlesec) ¦ heading style format
# Text
Bold ¦ \textbf{‸} ¦ Bold text ¦ bold strong weight
Italic ¦ \textit{‸} ¦ Italic text ¦ italic slanted
Emphasis ¦ \emph{‸} ¦ Emphasised text (italic, or upright inside italic) ¦ emphasize italic
Underline ¦ \underline{‸} ¦ Underlined text ¦ underscore
Typewriter ¦ \texttt{‸} ¦ Monospaced text ¦ monospace code verbatim
Small caps ¦ \textsc{‸} ¦ SMALL CAPS ¦ caps
Slanted ¦ \textsl{‸} ¦ Slanted (oblique) text ¦ oblique
Sans serif ¦ \textsf{‸} ¦ Sans-serif text ¦ font sans
Roman ¦ \textrm{‸} ¦ Serif (roman) text ¦ font serif
Upright ¦ \textup{‸} ¦ Upright text inside italic ¦ upright
Medium weight ¦ \textmd{‸} ¦ Normal weight ¦ weight
Normal text ¦ \textnormal{‸} ¦ Document default font ¦ reset
Bold with switch ¦ {\bfseries ‸} ¦ Bold until the closing brace ¦ bold switch
Italic with switch ¦ {\itshape ‸} ¦ Italic until the closing brace ¦ italic switch
Strike through ¦ \usepackage{ulem}¶\sout{‸} ¦ Crossed-out text (ulem) ¦ strikethrough cancel delete
Highlight ¦ \usepackage{soul}¶\hl{‸} ¦ Marker highlight (soul) ¦ highlight marker color
Superscript text ¦ \textsuperscript{‸} ¦ Raised text ¦ superscript sup
Subscript text ¦ \textsubscript{‸} ¦ Lowered text (needs fixltx2e or LaTeX 2015+) ¦ subscript sub
Quotation marks ¦ ``‸'' ¦ Typographic double quotes ¦ quote quotes
Single quotes ¦ `‸' ¦ Typographic single quotes ¦ quote
Quote block ¦ \begin{quote}¶‸¶\end{quote} ¦ Indented short quotation ¦ blockquote
Long quotation ¦ \begin{quotation}¶‸¶\end{quotation} ¦ Indented quotation with paragraph indents ¦ blockquote
Verse ¦ \begin{verse}¶‸ \\¶\end{verse} ¦ Poetry; lines end with \\ ¦ poem
Line break ¦ \\ ¦ Break the line (without a new paragraph) ¦ newline linebreak
Line break with space ¦ \\[1em] ¦ Break and add vertical space ¦ newline
New line command ¦ \newline ¦ Break the line ¦ linebreak
Paragraph break ¦ ¶¶ ¦ A blank line starts a new paragraph ¦ paragraph
No indent ¦ \noindent ¦ Do not indent this paragraph ¦ indentation
Centered text ¦ \begin{center}¶‸¶\end{center} ¦ Center lines ¦ align middle
Left aligned ¦ \begin{flushleft}¶‸¶\end{flushleft} ¦ Ragged right text ¦ align
Right aligned ¦ \begin{flushright}¶‸¶\end{flushright} ¦ Ragged left text ¦ align
Justified again ¦ \justifying ¦ Justify text (ragged2e package) ¦ align justify
Center one paragraph ¦ \centering ¦ Center everything until the end of the group ¦ align
Footnote ¦ \footnote{‸} ¦ A numbered note at the page bottom ¦ note
Margin note ¦ \marginpar{‸} ¦ A note in the margin ¦ sidenote
Hyphenation hint ¦ super\-cali\-fragilistic ¦ Allowed places to break a word ¦ hyphen
No break space ¦ ~ ¦ A space where the line may not break ¦ nbsp tie
Thin space in text ¦ \, ¦ A thin space (e.g. 5\,km) ¦ space
Horizontal space ¦ \hspace{‸} ¦ Fixed horizontal gap, e.g. 1cm ¦ gap
Fill space ¦ \hfill ¦ Stretch the gap to push things apart ¦ stretch
Vertical space ¦ \vspace{‸} ¦ Fixed vertical gap ¦ gap skip
Big skip ¦ \bigskip ¦ A large vertical gap ¦ space
Medium skip ¦ \medskip ¦ A medium vertical gap ¦ space
Small skip ¦ \smallskip ¦ A small vertical gap ¦ space
Horizontal rule ¦ \rule{\textwidth}{0.4pt} ¦ A line of given width and thickness ¦ line hr
Dots ¦ \ldots ¦ Ellipsis … ¦ ellipsis
Today's date ¦ \today ¦ The current date ¦ date
LaTeX logo ¦ \LaTeX{} ¦ The LaTeX logo ¦ logo tex
Verbatim inline ¦ \verb|‸| ¦ Literal text inline ¦ code literal
Verbatim block ¦ \begin{verbatim}¶‸¶\end{verbatim} ¦ Literal text block, no commands ¦ code literal
Special characters ¦ \% \$ \& \# \_ \{ \} ¦ Characters that need a backslash ¦ escape percent dollar ampersand hash underscore
Backslash ¦ \textbackslash ¦ A printed backslash ¦ escape
Tilde and caret ¦ \textasciitilde \textasciicircum ¦ Printed ~ and ^ ¦ escape
Accents ¦ \'e \`e \^e \"e \~n \c{c} ¦ Accented letters without UTF-8 ¦ umlaut acute grave cedilla
Ligature breaker ¦ \"{}  ¦ Placeholder to stop ligatures ¦ ligature
En and em dash ¦ -- --- ¦ En dash – and em dash — ¦ hyphen dash
Non-breaking hyphen ¦ \mbox{‸} ¦ Keep text together on a line ¦ nobreak
# Fonts
Font size tiny ¦ {\tiny ‸} ¦ Smallest text ¦ size
Font size small ¦ {\small ‸} ¦ Small text ¦ size
Font size large ¦ {\large ‸} ¦ Large text ¦ size big
Font size Large ¦ {\Large ‸} ¦ Larger text ¦ size big
Font size huge ¦ {\Huge ‸} ¦ Largest text ¦ size big
All size commands ¦ \tiny \scriptsize \footnotesize \small \normalsize \large \Large \LARGE \huge \Huge ¦ From smallest to largest ¦ size
Set an exact size ¦ {\fontsize{12pt}{14pt}\selectfont ‸} ¦ Font size and line spacing ¦ size leading
Line spacing ¦ \usepackage{setspace}¶\onehalfspacing ¦ Change line spacing (setspace) ¦ double spacing leading
Double spacing ¦ \usepackage{setspace}¶\doublespacing ¦ Double line spacing ¦ spacing
Other font (XeLaTeX) ¦ \usepackage{fontspec}¶\setmainfont{‸} ¦ Use a system font with XeLaTeX or LuaLaTeX ¦ font family otf ttf
Latin Modern ¦ \usepackage{lmodern} ¦ Scalable Computer Modern fonts ¦ font
Times-like font ¦ \usepackage{mathptmx} ¦ Times Roman text and math ¦ font times
Sans serif document ¦ \renewcommand{\familydefault}{\sfdefault} ¦ Make sans serif the default ¦ font
Monospace default ¦ \renewcommand{\familydefault}{\ttdefault} ¦ Make typewriter the default ¦ font
# Lists
Bulleted list ¦ \begin{itemize}¶  \item ‸¶\end{itemize} ¦ Unordered list ¦ bullets ul
Numbered list ¦ \begin{enumerate}¶  \item ‸¶\end{enumerate} ¦ Ordered list ¦ numbers ol
Description list ¦ \begin{description}¶  \item[Term] ‸¶\end{description} ¦ Terms with explanations ¦ definition dl
List item ¦ \item ‸ ¦ A new list entry ¦ bullet
Compact lists ¦ \usepackage{enumitem}¶\begin{itemize}[noitemsep]¶  \item ‸¶\end{itemize} ¦ Tighter list spacing (enumitem) ¦ spacing
Custom enumerate label ¦ \begin{enumerate}[label=(\alph*)]¶  \item ‸¶\end{enumerate} ¦ (a), (b), … labels (enumitem) ¦ letters roman label
Custom bullet ¦ \item[$\star$] ‸ ¦ A single item with its own marker ¦ marker
Roman numerals ¦ \renewcommand{\labelenumi}{\roman{enumi}.} ¦ i., ii., … ¦ numbering
Continue numbering ¦ \begin{enumerate}[resume]¶  \item ‸¶\end{enumerate} ¦ Carry on counting after an interruption ¦ resume
Nested list ¦ \begin{itemize}¶  \item A¶  \begin{itemize}¶    \item ‸¶  \end{itemize}¶\end{itemize} ¦ A list inside a list ¦ sublist
Checklist ¦ \usepackage{pifont}¶\item[\ding{51}] ‸ ¦ Check mark items (pifont) ¦ check tick
# Math
Inline math ¦ $‸$ ¦ Math inside a line ¦ formula equation
Display math ¦ \[¶  ‸¶\] ¦ Unnumbered formula on its own line ¦ formula equation
Equation ¦ \begin{equation}¶  ‸¶\end{equation} ¦ Numbered equation ¦ formula number
Equation without number ¦ \begin{equation*}¶  ‸¶\end{equation*} ¦ Display math, no number (amsmath) ¦ formula
Aligned equations ¦ \begin{align}¶  ‸ &= \\¶\end{align} ¦ Several equations aligned at & (amsmath) ¦ system multiple
Aligned, no numbers ¦ \begin{align*}¶  ‸ &= \\¶\end{align*} ¦ Aligned and unnumbered ¦ system
Gather equations ¦ \begin{gather}¶  ‸¶\end{gather} ¦ Centered equations, no alignment ¦ system multiple
Split a long equation ¦ \begin{equation}¶\begin{split}¶  ‸ &= \\¶  &= ¶\end{split}¶\end{equation} ¦ One equation over several lines ¦ long break
Cases ¦ f(x)=\begin{cases}¶  ‸ & x>0 \\¶   & x\le 0¶\end{cases} ¦ Piecewise definition ¦ piecewise
Fraction ¦ \frac{‸}{} ¦ Numerator over denominator ¦ divide ratio
Text-style fraction ¦ \tfrac{‸}{} ¦ Small fraction ¦ inline
Display fraction ¦ \dfrac{‸}{} ¦ Large fraction in text ¦ big
Binomial ¦ \binom{n}{‸} ¦ n choose k ¦ choose
Square root ¦ \sqrt{‸} ¦ Square root ¦ radical
n-th root ¦ \sqrt[n]{‸} ¦ Root of degree n ¦ radical
Superscript ¦ x^{‸} ¦ Exponent ¦ power exponent
Subscript ¦ x_{‸} ¦ Index ¦ index
Sum ¦ \sum_{i=1}^{n} ‸ ¦ Summation with limits ¦ sigma
Product ¦ \prod_{i=1}^{n} ‸ ¦ Product with limits ¦ pi
Integral ¦ \int_{a}^{b} ‸ \,dx ¦ Definite integral ¦ calculus
Double integral ¦ \iint_{D} ‸ \,dA ¦ Double integral (amsmath) ¦ calculus
Contour integral ¦ \oint_{C} ‸ \,ds ¦ Closed-path integral ¦ calculus
Limit ¦ \lim_{x \to ‸} ¦ Limit ¦ calculus
Derivative ¦ \frac{d}{dx} ‸ ¦ Ordinary derivative ¦ calculus differentiate
Partial derivative ¦ \frac{\partial ‸}{\partial x} ¦ Partial derivative ¦ calculus
Infinity ¦ \infty ¦ Infinity symbol ¦ symbol
Vector ¦ \vec{‸} ¦ Arrow over a symbol ¦ arrow
Bold math ¦ \mathbf{‸} ¦ Bold upright math symbols ¦ vector matrix
Bold italic math ¦ \boldsymbol{‸} ¦ Bold Greek or italic symbols (amsmath) ¦ vector
Blackboard bold ¦ \mathbb{R} ¦ Number sets: R, N, Z, Q, C (amssymb) ¦ real natural integers
Calligraphic ¦ \mathcal{‸} ¦ Script capitals ¦ script
Fraktur ¦ \mathfrak{‸} ¦ Gothic letters ¦ gothic
Roman in math ¦ \mathrm{‸} ¦ Upright text inside math ¦ unit
Text in math ¦ \text{‸} ¦ Ordinary text inside a formula ¦ words
Hat ¦ \hat{‸} ¦ Hat accent ¦ accent
Bar ¦ \bar{‸} ¦ Bar over a symbol ¦ accent mean
Wide bar ¦ \overline{‸} ¦ Line over an expression ¦ closure
Tilde ¦ \tilde{‸} ¦ Tilde accent ¦ accent
Dot ¦ \dot{‸} ¦ Time derivative dot ¦ accent
Overbrace ¦ \overbrace{‸}^{text} ¦ Brace above an expression ¦ annotate
Underbrace ¦ \underbrace{‸}_{text} ¦ Brace below an expression ¦ annotate
Left and right brackets ¦ \left( ‸ \right) ¦ Brackets that grow with the content ¦ delimiter parentheses size
Absolute value ¦ \left| ‸ \right| ¦ Bars that grow ¦ abs
Norm ¦ \left\| ‸ \right\| ¦ Double bars ¦ length
Floor and ceiling ¦ \lfloor ‸ \rfloor ¦ Floor brackets (\lceil \rceil for ceiling) ¦ round
Angle brackets ¦ \langle ‸ \rangle ¦ Inner product brackets ¦ bra ket
Matrix ¦ \begin{pmatrix}¶  ‸ & \\¶   & ¶\end{pmatrix} ¦ Matrix with round brackets ¦ array
Square-bracket matrix ¦ \begin{bmatrix}¶  ‸ & \\¶   & ¶\end{bmatrix} ¦ Matrix with square brackets ¦ array
Determinant ¦ \begin{vmatrix}¶  ‸ & \\¶   & ¶\end{vmatrix} ¦ Matrix with bars ¦ array
Plain matrix ¦ \begin{matrix}¶  ‸ & \\¶   & ¶\end{matrix} ¦ Matrix without brackets ¦ array
Small matrix ¦ \begin{smallmatrix}‸ & \\ & \end{smallmatrix} ¦ Matrix that fits in a line ¦ inline
Arrows ¦ \to \Rightarrow \Leftrightarrow \mapsto ¦ Common arrows ¦ implies iff
Long arrows ¦ \longrightarrow \Longrightarrow ¦ Longer arrows ¦ implies
Arrow with label ¦ \xrightarrow{‸} ¦ Arrow with text above it ¦ reaction
Relations ¦ \le \ge \ne \approx \equiv \sim \propto ¦ Comparison symbols ¦ less greater equal
Set operations ¦ \in \notin \subset \subseteq \cup \cap \emptyset ¦ Set theory ¦ union intersection
Logic ¦ \forall \exists \neg \land \lor \implies ¦ Logic symbols ¦ quantifier
Greek lowercase ¦ \alpha \beta \gamma \delta \epsilon \theta \lambda \mu \pi \sigma \phi \omega ¦ Greek letters ¦ alpha beta gamma
Greek uppercase ¦ \Gamma \Delta \Theta \Lambda \Pi \Sigma \Phi \Omega ¦ Capital Greek letters ¦ greek
Dots in math ¦ \ldots \cdots \vdots \ddots ¦ Ellipses in formulas ¦ dots
Math operator ¦ \operatorname{‸} ¦ Upright operator name (amsmath) ¦ function
Declare an operator ¦ \DeclareMathOperator{\argmax}{arg\,max} ¦ Define a new operator in the preamble ¦ function
Named functions ¦ \sin \cos \tan \log \ln \exp \max \min \det ¦ Upright function names ¦ trigonometric
Modulo ¦ a \bmod b ¦ Binary mod; \pmod{n} for (mod n) ¦ remainder
Math spacing ¦ \, \: \; \quad \qquad ¦ Thin, medium, thick, 1em and 2em space ¦ space
Negative space ¦ \! ¦ Pull symbols together ¦ space
Number the equation ¦ \label{eq:‸} ¦ Name an equation to refer to later ¦ reference
Tag an equation ¦ \tag{‸} ¦ A custom equation number ¦ number
No number for one line ¦ \nonumber ¦ Skip the number on this line ¦ align
Boxed formula ¦ \boxed{‸} ¦ Frame a formula ¦ frame highlight
Colored formula ¦ \usepackage{xcolor}¶{\color{red} $‸$} ¦ Coloured math ¦ color
Theorem environment ¦ \usepackage{amsthm}¶\newtheorem{theorem}{Theorem} ¦ Declare theorem-like environments ¦ lemma proof definition
Theorem ¦ \begin{theorem}¶‸¶\end{theorem} ¦ A numbered theorem ¦ lemma
Proof ¦ \begin{proof}¶‸¶\end{proof} ¦ A proof ending with a box ¦ qed
Definition ¦ \newtheorem{definition}{Definition}[section] ¦ Define a definition environment ¦ theorem
Remark style ¦ \theoremstyle{remark} ¦ Switch theorem style before \newtheorem ¦ definition plain
# Tables
Table (tabular) ¦ \begin{tabular}{ll}¶  ‸ & \\¶   & ¶\end{tabular} ¦ A table; column letters l c r ¦ grid columns
Table with lines ¦ \begin{tabular}{|l|c|r|}¶  \hline¶  ‸ & & \\ \hline¶\end{tabular} ¦ Vertical and horizontal rules ¦ border
Professional table ¦ \usepackage{booktabs}¶\begin{tabular}{lcr}¶  \toprule¶  ‸ & & \\¶  \midrule¶   & & \\¶  \bottomrule¶\end{tabular} ¦ Clean rules (booktabs) ¦ rules
Floating table ¦ \begin{table}[htbp]¶  \centering¶  \caption{‸}¶  \label{tab:}¶  \begin{tabular}{ll}¶     & \\¶  \end{tabular}¶\end{table} ¦ A table with caption that can move ¦ float caption
Horizontal line ¦ \hline ¦ A rule between rows ¦ border
Partial rule ¦ \cline{2-3} ¦ A rule over some columns ¦ border
Merge columns ¦ \multicolumn{2}{c}{‸} ¦ A cell spanning columns ¦ colspan
Merge rows ¦ \usepackage{multirow}¶\multirow{2}{*}{‸} ¦ A cell spanning rows (multirow) ¦ rowspan
Column width ¦ \begin{tabular}{p{4cm}l}¶  ‸ & \\¶\end{tabular} ¦ A wrapping column of fixed width ¦ paragraph wrap
Stretching table ¦ \usepackage{tabularx}¶\begin{tabularx}{\textwidth}{lX}¶  ‸ & \\¶\end{tabularx} ¦ A table as wide as the text (tabularx) ¦ full width
Long table ¦ \usepackage{longtable}¶\begin{longtable}{ll}¶  ‸ & \\¶\end{longtable} ¦ A table that breaks across pages ¦ multipage
Row height ¦ \renewcommand{\arraystretch}{1.3} ¦ More space between rows ¦ padding
Column spacing ¦ \setlength{\tabcolsep}{8pt} ¦ Space between columns ¦ padding
Cell colour ¦ \usepackage[table]{xcolor}¶\rowcolor{gray!20} ¦ Colour a row (xcolor) ¦ shading background
Align on decimals ¦ \usepackage{siunitx}¶\begin{tabular}{S}¶  ‸¶\end{tabular} ¦ Numbers aligned on the decimal point ¦ number
Rotated table ¦ \usepackage{rotating}¶\begin{sidewaystable}¶‸¶\end{sidewaystable} ¦ A table on a landscape page ¦ landscape
Resize table ¦ \resizebox{\textwidth}{!}{‸} ¦ Shrink a table to fit (graphicx) ¦ scale fit
Array of math ¦ \begin{array}{cc}¶  ‸ & \\¶\end{array} ¦ A table inside math mode ¦ matrix
# Figures
Insert an image ¦ \includegraphics[width=0.8\textwidth]{‸} ¦ Put a picture in the page (graphicx) ¦ picture png jpg pdf
Floating figure ¦ \begin{figure}[htbp]¶  \centering¶  \includegraphics[width=0.8\textwidth]{‸}¶  \caption{}¶  \label{fig:}¶\end{figure} ¦ A figure with caption that can move ¦ float image
Graphics package ¦ \usepackage{graphicx} ¦ Needed for \includegraphics ¦ image
Graphics folder ¦ \graphicspath{{figures/}} ¦ Where to look for images ¦ path directory
Scale an image ¦ \includegraphics[scale=0.5]{‸} ¦ Resize by a factor ¦ size
Rotate an image ¦ \includegraphics[angle=90]{‸} ¦ Turn an image ¦ rotate
Crop an image ¦ \includegraphics[trim=0 0 0 0,clip]{‸} ¦ Cut edges: left bottom right top ¦ trim
Side-by-side figures ¦ \usepackage{subcaption}¶\begin{subfigure}{0.48\textwidth}¶  \includegraphics[width=\linewidth]{‸}¶  \caption{}¶\end{subfigure} ¦ Subfigures with sub-captions ¦ subfigure
Wrap text around figure ¦ \usepackage{wrapfig}¶\begin{wrapfigure}{r}{0.4\textwidth}¶  \includegraphics[width=\linewidth]{‸}¶\end{wrapfigure} ¦ Text flows around a picture ¦ float
Caption ¦ \caption{‸} ¦ Caption of a figure or table (put \label after it) ¦ title
Caption without number ¦ \caption*{‸} ¦ Unnumbered caption (caption package) ¦ title
Short caption ¦ \caption[Short]{Long caption} ¦ A short version for the list of figures ¦ lof
Float placement ¦ \begin{figure}[!htb] ¦ h here, t top, b bottom, p page; ! forces ¦ position
Keep float here ¦ \usepackage{float}¶\begin{figure}[H] ¦ H puts the float exactly here (float) ¦ position
Landscape page ¦ \usepackage{pdflscape}¶\begin{landscape}¶‸¶\end{landscape} ¦ Rotate a page ¦ sideways
TikZ picture ¦ \usepackage{tikz}¶\begin{tikzpicture}¶  \draw (0,0) -- (2,1);¶\end{tikzpicture} ¦ Draw graphics in LaTeX ¦ drawing diagram
TikZ node ¦ \node[draw,circle] (a) at (0,0) {‸}; ¦ A labelled shape ¦ graph
TikZ arrow ¦ \draw[->] (0,0) -- (2,0); ¦ A line with an arrowhead ¦ line
TikZ libraries ¦ \usetikzlibrary{arrows.meta,positioning} ¦ Load TikZ extras ¦ library
Plot with pgfplots ¦ \usepackage{pgfplots}¶\begin{tikzpicture}¶\begin{axis}¶\addplot{x^2};¶\end{axis}¶\end{tikzpicture} ¦ A function plot ¦ graph chart
Plot data ¦ \addplot table {‸}; ¦ Plot from a data file (pgfplots) ¦ csv
# References
Label ¦ \label{‸} ¦ Name a place to refer to ¦ anchor
Reference ¦ \ref{‸} ¦ The number of a labelled thing ¦ cross reference
Page reference ¦ \pageref{‸} ¦ The page of a label ¦ page
Equation reference ¦ \eqref{‸} ¦ A reference in brackets, e.g. (3) (amsmath) ¦ equation
Smart reference ¦ \usepackage{cleveref}¶\cref{‸} ¦ Writes "figure 2" for you (cleveref) ¦ automatic
Name reference ¦ \nameref{‸} ¦ The title of a labelled section (hyperref) ¦ title
Citation ¦ \cite{‸} ¦ Cite a bibliography entry ¦ reference bibtex
Citation with page ¦ \cite[p.~5]{‸} ¦ Cite with a page or note ¦ pages
Several citations ¦ \cite{a,b,‸} ¦ Cite more than one ¦ multiple
Text citation (natbib) ¦ \usepackage{natbib}¶\citet{‸} ¦ Author (year) style ¦ author year
Parenthetical citation ¦ \citep{‸} ¦ (Author, year) style (natbib) ¦ author year
Bibliography (BibTeX) ¦ \bibliographystyle{plain}¶\bibliography{‸} ¦ Print references from a .bib file ¦ references bib
Bibliography (biblatex) ¦ \usepackage[backend=biber,style=numeric]{biblatex}¶\addbibresource{‸.bib} ¦ Modern bibliography setup ¦ references biber
Print biblatex bibliography ¦ \printbibliography ¦ Print the reference list ¦ references
Manual bibliography ¦ \begin{thebibliography}{9}¶  \bibitem{‸} ¦ A hand-written reference list ¦ references
BibTeX article entry ¦ @article{key,¶  author = {‸},¶  title = {},¶  journal = {},¶  year = {},¶} ¦ A journal article for the .bib file ¦ bib
BibTeX book entry ¦ @book{key,¶  author = {‸},¶  title = {},¶  publisher = {},¶  year = {},¶} ¦ A book for the .bib file ¦ bib
Hyperlinks ¦ \usepackage{hyperref} ¦ Clickable references, URLs and contents ¦ links pdf
Web link ¦ \href{https://‸}{text} ¦ A clickable link with text (hyperref) ¦ url
Plain URL ¦ \url{‸} ¦ A URL that breaks nicely ¦ web
Link colours ¦ \hypersetup{colorlinks=true,linkcolor=blue,urlcolor=blue} ¦ Coloured links instead of boxes ¦ hyperref
PDF metadata ¦ \hypersetup{pdftitle={‸},pdfauthor={}} ¦ Set the PDF title and author ¦ hyperref
Glossary entry ¦ \usepackage{glossaries}¶\newglossaryentry{key}{name={‸},description={}} ¦ Define a glossary term ¦ acronym
# Page layout
Margins ¦ \usepackage[margin=2.5cm]{geometry} ¦ Set page margins (geometry) ¦ paper size
Paper size ¦ \usepackage[a4paper]{geometry} ¦ A4, letterpaper, … ¦ page
Landscape ¦ \usepackage[landscape]{geometry} ¦ Landscape orientation ¦ orientation
Headers and footers ¦ \usepackage{fancyhdr}¶\pagestyle{fancy}¶\fancyhead[L]{‸} ¦ Custom running headers (fancyhdr) ¦ header footer
Footer page number ¦ \fancyfoot[C]{\thepage} ¦ Page number in the footer ¦ numbering
Remove page numbers ¦ \pagestyle{empty} ¦ No headers or numbers ¦ blank
Page numbering style ¦ \pagenumbering{roman} ¦ roman, arabic, alph ¦ numbers
Start page number ¦ \setcounter{page}{1} ¦ Reset the page counter ¦ numbering
Paragraph spacing ¦ \setlength{\parskip}{0.5em}¶\setlength{\parindent}{0pt} ¦ Space between paragraphs, no indent ¦ indentation
Text width ¦ \textwidth ¦ The width of the text block ¦ length
Line width ¦ \linewidth ¦ The current line width (in lists too) ¦ length
Page break control ¦ \pagebreak[4] ¦ Suggest a break (0 weak … 4 forced) ¦ break
Keep on one page ¦ \begin{minipage}{\linewidth}¶‸¶\end{minipage} ¦ A box that cannot split ¦ together
Columns ¦ \usepackage{multicol}¶\begin{multicols}{2}¶‸¶\end{multicols} ¦ Balanced columns (multicol) ¦ newspaper
Side by side ¦ \begin{minipage}{0.48\textwidth}¶‸¶\end{minipage}\hfill¶\begin{minipage}{0.48\textwidth}¶¶\end{minipage} ¦ Two blocks next to each other ¦ columns
Box ¦ \fbox{‸} ¦ Text in a frame ¦ border
Framed paragraph ¦ \usepackage{framed}¶\begin{framed}¶‸¶\end{framed} ¦ A framed block (framed) ¦ box
Fancy box ¦ \usepackage{tcolorbox}¶\begin{tcolorbox}[title=‸]¶\end{tcolorbox} ¦ Coloured boxes (tcolorbox) ¦ callout
Page background ¦ \usepackage{background} ¦ Add a watermark or border ¦ watermark
Line numbers ¦ \usepackage{lineno}¶\linenumbers ¦ Number the lines of text ¦ review
Watermark ¦ \usepackage{draftwatermark} ¦ A DRAFT mark on every page ¦ draft
Draft mode ¦ \documentclass[draft]{article} ¦ Faster compile, marks overfull boxes ¦ speed
Counters ¦ \newcounter{‸}¶\stepcounter{} ¦ Your own counter ¦ number
Set counter ¦ \setcounter{section}{0} ¦ Set a counter value ¦ number
# Macros
New command ¦ \newcommand{\‸}[1]{#1} ¦ Define a shortcut with arguments ¦ macro definition
Renew command ¦ \renewcommand{\‸}{} ¦ Change an existing command ¦ macro redefine
Provide command ¦ \providecommand{\‸}{} ¦ Define only if not yet defined ¦ macro
New environment ¦ \newenvironment{‸}{begin code}{end code} ¦ Define your own environment ¦ macro
Command with option ¦ \newcommand{\‸}[2][default]{#1 #2} ¦ A command with an optional first argument ¦ argument
If defined ¦ \ifdefined\‸ \else \fi ¦ Test whether a command exists ¦ conditional
Conditional ¦ \usepackage{ifthen}¶\ifthenelse{\equal{a}{b}}{yes}{no} ¦ Simple if-then-else (ifthen) ¦ if
Length ¦ \newlength{\‸}¶\setlength{\‸}{1cm} ¦ Define a length ¦ dimension
Units ¦ \usepackage{siunitx}¶\SI{9.81}{\metre\per\second\squared} ¦ Numbers with units (siunitx) ¦ number si
Number format ¦ \num{1234567.89} ¦ Format a number (siunitx) ¦ thousands
Chemistry ¦ \usepackage[version=4]{mhchem}¶\ce{H2O} ¦ Chemical formulas (mhchem) ¦ molecule
Colours ¦ \usepackage{xcolor} ¦ Colour support ¦ color
Coloured text ¦ \textcolor{red}{‸} ¦ Colour some text ¦ color red blue
Define a colour ¦ \definecolor{mycolor}{RGB}{255,128,0} ¦ A named colour ¦ color rgb
Background colour ¦ \colorbox{yellow}{‸} ¦ Text on a coloured background ¦ highlight
Page colour ¦ \pagecolor{black} ¦ Colour the whole page ¦ dark
Code listing ¦ \usepackage{listings}¶\begin{lstlisting}[language=Python]¶‸¶\end{lstlisting} ¦ Source code with syntax colours (listings) ¦ code program
Inline code ¦ \lstinline|‸| ¦ Short code inside a line (listings) ¦ code
Minted code ¦ \usepackage{minted}¶\begin{minted}{python}¶‸¶\end{minted} ¦ Highlighted code with Pygments (needs -shell-escape) ¦ code
Algorithm ¦ \usepackage{algorithm,algpseudocode}¶\begin{algorithm}¶\caption{‸}¶\begin{algorithmic}[1]¶\State ¶\end{algorithmic}¶\end{algorithm} ¦ Pseudocode ¦ pseudo
Todo notes ¦ \usepackage{todonotes}¶\todo{‸} ¦ Notes in the margin while writing ¦ comment review
Quote with source ¦ \usepackage{csquotes}¶\enquote{‸} ¦ Language-aware quotation marks ¦ quote
Blind text ¦ \usepackage{lipsum}¶\lipsum[1-2] ¦ Placeholder paragraphs ¦ dummy lorem
Beamer frame ¦ \begin{frame}{‸}¶¶\end{frame} ¦ One slide (beamer class) ¦ presentation slide
Beamer title slide ¦ \frame{\titlepage} ¦ The title slide ¦ presentation
Beamer pause ¦ \pause ¦ Reveal the rest on the next click ¦ presentation animation
Beamer columns ¦ \begin{columns}¶\begin{column}{0.5\textwidth}‸\end{column}¶\end{columns} ¦ Two columns on a slide ¦ presentation
Beamer theme ¦ \usetheme{Madrid}¶\usecolortheme{beaver} ¦ Slide look ¦ presentation
Letter ¦ \documentclass{letter}¶\begin{letter}{Address}¶\opening{Dear ‸,}¶\closing{Sincerely,}¶\end{letter} ¦ A letter ¦ mail
Curriculum vitae ¦ \usepackage{enumitem}¶\begin{description}[leftmargin=3cm,style=nextline] ¦ A simple list layout often used for CVs ¦ resume
)HELP";

std::vector<Entry> build() {
    std::vector<Entry> out;
    std::string category;
    std::size_t pos = 0;
    while (pos < kTable.size()) {
        auto nl = kTable.find('\n', pos);
        std::string_view line = kTable.substr(pos, nl == std::string_view::npos ? nl : nl - pos);
        pos = nl == std::string_view::npos ? kTable.size() : nl + 1;
        if (line.empty()) continue;
        if (line.starts_with("# ")) { category = std::string(line.substr(2)); continue; }
        std::vector<std::string> f;
        std::size_t a = 0;
        constexpr std::string_view sep = "\xC2\xA6";   // ¦
        while (true) {
            const auto b = line.find(sep, a);
            std::string_view part = line.substr(a, b == std::string_view::npos ? b : b - a);
            while (!part.empty() && part.front() == ' ') part.remove_prefix(1);
            while (!part.empty() && part.back() == ' ') part.remove_suffix(1);
            f.emplace_back(part);
            if (b == std::string_view::npos) break;
            a = b + sep.size();
        }
        if (f.size() < 3) continue;
        out.push_back({category, f[0], f[1], f[2], f.size() > 3 ? f[3] : std::string()});
    }
    return out;
}

std::string lower(std::string_view s) {
    std::string o(s);
    for (char& c : o) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return o;
}

}  // namespace

const std::vector<Entry>& entries() {
    static const std::vector<Entry> all = build();
    return all;
}

std::string insertion(const Entry& e) {
    std::string out;
    const std::string_view br = "\xC2\xB6", mark = "\xE2\x80\xB8";   // ¶ and ‸
    for (std::size_t i = 0; i < e.code.size();) {
        if (std::string_view(e.code).substr(i, br.size()) == br) { out += '\n'; i += br.size(); }
        else if (std::string_view(e.code).substr(i, mark.size()) == mark) { out += '\x01'; i += mark.size(); }
        else out += e.code[i++];
    }
    return out;
}

std::vector<int> search(std::string_view query) {
    const auto& all = entries();
    std::vector<std::string> words;
    {
        std::istringstream in{lower(query)};
        for (std::string w; in >> w;) words.push_back(w);
    }
    std::vector<std::pair<int, int>> scored;   // score, index
    for (int i = 0; i < static_cast<int>(all.size()); ++i) {
        const Entry& e = all[static_cast<std::size_t>(i)];
        const std::string title = lower(e.title), kw = lower(e.keywords), desc = lower(e.description), code = lower(e.code), cat = lower(e.category);
        int score = 0;
        bool ok = true;
        for (const auto& w : words) {
            int s = 0;
            if (title == w) s = 100;
            else if (title.starts_with(w)) s = 60;
            else if (title.find(w) != std::string::npos) s = 40;
            else if (kw.find(w) != std::string::npos) s = 30;
            else if (desc.find(w) != std::string::npos) s = 15;
            else if (code.find(w) != std::string::npos) s = 10;
            else if (cat.find(w) != std::string::npos) s = 5;
            if (!s) { ok = false; break; }
            score += s;
        }
        if (ok) scored.emplace_back(-score, i);
    }
    if (!words.empty()) std::ranges::stable_sort(scored);
    std::vector<int> out;
    for (const auto& [s, i] : scored) out.push_back(i);
    return out;
}

}  // namespace syrax::help
