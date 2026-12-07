#include "CodeEditor.h"
#include <QPainter>
#include <QTextBlock>
#include <QKeyEvent>
#include <QDragEnterEvent>
#include <QMimeData>
#include <QFileInfo>
#include <QDir>
#include <QAbstractItemView>
#include <QScrollBar>
#include <QRegularExpression>
#include <climits>

LineNumberArea::LineNumberArea(CodeEditor* editor)
    : QWidget(editor)
    , m_editor(editor)
{
}

QSize LineNumberArea::sizeHint() const {
    return QSize(m_editor->lineNumberAreaWidth(), 0);
}

void LineNumberArea::paintEvent(QPaintEvent* event) {
    m_editor->lineNumberAreaPaintEvent(event);
}

CodeEditor::CodeEditor(QWidget* parent)
    : QPlainTextEdit(parent)
    , m_lineNumberArea(new LineNumberArea(this))
    , m_highlighter(new SyraxHighlighter(document()))
    , m_completer(new LaTeXCompleter(this))
{
    setObjectName(QStringLiteral("codeEditor"));

    // VS Code Windows default editor font: Consolas, 'Courier New', monospace at 14px
    QFont font(QStringLiteral("Consolas"));
    font.setFamilies({
        QStringLiteral("Consolas"),
        QStringLiteral("Courier New"),
        QStringLiteral("monospace")
    });
    font.setStyleHint(QFont::Monospace);
    font.setStyleStrategy(QFont::PreferAntialias);
    font.setPixelSize(14);
    font.setWeight(QFont::Normal);
    setFont(font);

    // 2px crisp cursor matching VS Code cursorWidth
    setCursorWidth(2);

    // Gutter and current line highlight
    connect(this, &CodeEditor::blockCountChanged, this, &CodeEditor::updateLineNumberAreaWidth);
    connect(this, &CodeEditor::updateRequest, this, &CodeEditor::updateLineNumberArea);
    connect(this, &CodeEditor::cursorPositionChanged, this, &CodeEditor::highlightCurrentLine);

    updateLineNumberAreaWidth(0);
    highlightCurrentLine();

    // Completer integration
    m_completer->setWidget(this);
    connect(m_completer, QOverload<const QString&>::of(&QCompleter::activated),
            this, &CodeEditor::insertCompletion);

    // Tab size: 4 spaces
    setTabStopDistance(fontMetrics().horizontalAdvance(QLatin1Char(' ')) * 4);
    setAcceptDrops(true);
}

int CodeEditor::lineNumberAreaWidth() {
    int digits = 1;
    int maxBlock = qMax(1, blockCount());
    while (maxBlock >= 10) {
        maxBlock /= 10;
        ++digits;
    }
    digits = qMax(4, digits); // VS Code lineNumbersMinChars equivalent
    int space = 18 + fontMetrics().horizontalAdvance(QLatin1Char('9')) * digits;
    return space;
}

void CodeEditor::updateLineNumberAreaWidth(int /* newBlockCount */) {
    setViewportMargins(lineNumberAreaWidth(), 0, 0, 0);
}

void CodeEditor::updateLineNumberArea(const QRect& rect, int dy) {
    if (dy) {
        m_lineNumberArea->scroll(0, dy);
    } else {
        m_lineNumberArea->update(0, rect.y(), m_lineNumberArea->width(), rect.height());
    }

    if (rect.contains(viewport()->rect())) {
        updateLineNumberAreaWidth(0);
    }
}

void CodeEditor::resizeEvent(QResizeEvent* event) {
    QPlainTextEdit::resizeEvent(event);
    QRect cr = contentsRect();
    m_lineNumberArea->setGeometry(QRect(cr.left(), cr.top(), lineNumberAreaWidth(), cr.height()));
}

void CodeEditor::highlightCurrentLine() {
    QList<QTextEdit::ExtraSelection> extraSelections;

    if (!isReadOnly()) {
        QTextEdit::ExtraSelection selection;
        QColor lineColor = QColor(QStringLiteral("#171c27"));
        selection.format.setBackground(lineColor);
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = textCursor();
        selection.cursor.clearSelection();
        extraSelections.append(selection);
    }

    addBracketMatch(extraSelections);
    setExtraSelections(extraSelections);

    QTextCursor tc = textCursor();
    emit cursorInfoChanged(tc.blockNumber() + 1, tc.positionInBlock() + 1);
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent* event) {
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), QColor(QStringLiteral("#0e1117")));

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    int currentLine = textCursor().blockNumber();

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            QString number = QString::number(blockNumber + 1);
            if (blockNumber == currentLine) {
                painter.setPen(QColor(QStringLiteral("#7AA2F7")));
                QFont boldF = painter.font();
                boldF.setBold(true);
                painter.setFont(boldF);
            } else {
                painter.setPen(QColor(QStringLiteral("#5c6480")));
                QFont normF = painter.font();
                normF.setBold(false);
                painter.setFont(normF);
            }
            // Right-aligned with 14px padding to text area, matching VS Code gutter spacing
            painter.drawText(0, top, m_lineNumberArea->width() - 14, fontMetrics().height(),
                             Qt::AlignRight, number);
        }

        block = block.next();
        top = bottom;
        bottom = top + qRound(blockBoundingRect(block).height());
        ++blockNumber;
    }
}

void CodeEditor::gotoLine(int line) {
    if (line < 1) line = 1;
    QTextCursor cursor(document()->findBlockByLineNumber(line - 1));
    if (!cursor.isNull()) {
        setTextCursor(cursor);
        ensureCursorVisible();
        setFocus();
    }
}

int CodeEditor::currentLineNumber() const {
    return textCursor().blockNumber() + 1;
}

int CodeEditor::currentColumnNumber() const {
    return textCursor().positionInBlock() + 1;
}

QString CodeEditor::textUnderCursor() const {
    // Completion prefix: everything from the last backslash on this line up to the cursor
    // (e.g. "\begi" or "\cite{ke"), or empty if there is no completable command here.
    QTextCursor tc = textCursor();
    const QString before = tc.block().text().left(tc.positionInBlock());
    const int bs = before.lastIndexOf(QLatin1Char('\\'));
    if (bs < 0) return QString();
    const QString seg = before.mid(bs);
    for (const QChar c : seg) {
        if (c.isSpace() || c == QLatin1Char('$') || c == QLatin1Char('%')) return QString();
    }
    return seg;
}

void CodeEditor::insertCompletion(const QString& completion) {
    if (m_completer->widget() != this) return;

    QTextCursor tc = textCursor();
    const int prefixLen = textUnderCursor().length();
    const QString indent = [&] {
        const QString line = tc.block().text();
        int n = 0;
        while (n < line.size() && line[n].isSpace()) ++n;
        return line.left(n);
    }();

    tc.beginEditBlock();
    tc.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, prefixLen);
    const int start = tc.selectionStart();

    QString text = completion;
    int caretOffset = -1;

    static const QRegularExpression beginRe(QStringLiteral(R"(^\\begin\{([A-Za-z*]+)\})"));
    const auto m = beginRe.match(completion);
    if (m.hasMatch() && m.captured(1) != QLatin1String("document")) {
        const QString env = m.captured(1);
        const int argStart = m.capturedEnd(0);
        const int emptyArg = completion.indexOf(QStringLiteral("{}"), argStart);
        const bool isList = env == QLatin1String("itemize") || env == QLatin1String("enumerate")
                         || env == QLatin1String("description");
        const QString bodyLine = indent + QLatin1Char('\t') + (isList ? QStringLiteral("\\item ") : QString());
        if (emptyArg >= 0) {
            text += QLatin1Char('\n') + bodyLine + QLatin1Char('\n') + indent + QStringLiteral("\\end{%1}").arg(env);
            caretOffset = emptyArg + 1;
        } else {
            text += QLatin1Char('\n') + bodyLine;
            caretOffset = text.length();
            text += QLatin1Char('\n') + indent + QStringLiteral("\\end{%1}").arg(env);
        }
    } else {
        const int emptyBrace = completion.indexOf(QStringLiteral("{}"));
        const int emptyBracket = completion.indexOf(QStringLiteral("[]"));
        if (emptyBrace >= 0 && (emptyBracket < 0 || emptyBrace < emptyBracket)) caretOffset = emptyBrace + 1;
        else if (emptyBracket >= 0) caretOffset = emptyBracket + 1;
    }

    tc.insertText(text);
    tc.setPosition(start + (caretOffset >= 0 ? caretOffset : text.length()));
    tc.endEditBlock();
    setTextCursor(tc);
}

bool CodeEditor::lineRange(int& firstBlock, int& lastBlock) const {
    QTextCursor tc = textCursor();
    const bool hasSel = tc.hasSelection();
    QTextCursor a(document()), b(document());
    a.setPosition(tc.selectionStart());
    b.setPosition(tc.selectionEnd());
    firstBlock = a.blockNumber();
    lastBlock = b.blockNumber();
    // A selection ending exactly at the start of a line does not include that line
    if (hasSel && lastBlock > firstBlock && b.positionInBlock() == 0) --lastBlock;
    return hasSel;
}

void CodeEditor::selectWholeBlocks(int firstBlock, int lastBlock) {
    QTextBlock fb = document()->findBlockByNumber(firstBlock);
    QTextBlock lb = document()->findBlockByNumber(lastBlock);
    if (!fb.isValid() || !lb.isValid()) return;
    QTextCursor tc(document());
    tc.setPosition(fb.position());
    tc.setPosition(lb.position() + lb.length() - 1, QTextCursor::KeepAnchor);
    setTextCursor(tc);
}

void CodeEditor::indentSelection(bool indent) {
    int first, last;
    lineRange(first, last);
    QTextCursor tc(document());
    tc.beginEditBlock();
    for (int i = first; i <= last; ++i) {
        QTextBlock blk = document()->findBlockByNumber(i);
        if (!blk.isValid()) break;
        tc.setPosition(blk.position());
        if (indent) {
            if (!blk.text().isEmpty()) tc.insertText(QStringLiteral("\t"));
        } else {
            const QString t = blk.text();
            int n = 0;
            if (!t.isEmpty() && t[0] == QLatin1Char('\t')) n = 1;
            else while (n < 4 && n < t.size() && t[n] == QLatin1Char(' ')) ++n;
            if (n > 0) {
                tc.movePosition(QTextCursor::Right, QTextCursor::KeepAnchor, n);
                tc.removeSelectedText();
            }
        }
    }
    tc.endEditBlock();
    selectWholeBlocks(first, last);
}

void CodeEditor::toggleComment() {
    int first, last;
    const bool hadSel = lineRange(first, last);
    const int col = textCursor().positionInBlock();

    bool allCommented = true;
    int minIndent = INT_MAX;
    bool anyText = false;
    for (int i = first; i <= last; ++i) {
        const QString t = document()->findBlockByNumber(i).text();
        const QString tr = t.trimmed();
        if (tr.isEmpty()) continue;
        anyText = true;
        if (!tr.startsWith(QLatin1Char('%'))) allCommented = false;
        int n = 0;
        while (n < t.size() && t[n].isSpace()) ++n;
        minIndent = qMin(minIndent, n);
    }
    if (!anyText) return;

    QTextCursor tc(document());
    tc.beginEditBlock();
    for (int i = first; i <= last; ++i) {
        QTextBlock blk = document()->findBlockByNumber(i);
        const QString t = blk.text();
        if (t.trimmed().isEmpty()) continue;
        if (allCommented) {
            int n = 0;
            while (n < t.size() && t[n].isSpace()) ++n;
            int len = 1;
            if (n + 1 < t.size() && t[n + 1] == QLatin1Char(' ')) len = 2;
            tc.setPosition(blk.position() + n);
            tc.setPosition(blk.position() + n + len, QTextCursor::KeepAnchor);
            tc.removeSelectedText();
        } else {
            tc.setPosition(blk.position() + minIndent);
            tc.insertText(QStringLiteral("% "));
        }
    }
    tc.endEditBlock();

    if (hadSel) {
        selectWholeBlocks(first, last);
    } else {
        QTextBlock blk = document()->findBlockByNumber(first);
        QTextCursor c(document());
        c.setPosition(blk.position() + qMin(col, qMax(0, blk.length() - 1)));
        setTextCursor(c);
    }
}

void CodeEditor::moveLines(bool up) {
    int first, last;
    const bool hadSel = lineRange(first, last);
    const int col = textCursor().positionInBlock();
    if (up ? first == 0 : last >= blockCount() - 1) return;

    auto joinLines = [&](int a, int b) {
        QStringList l;
        for (int i = a; i <= b; ++i) l << document()->findBlockByNumber(i).text();
        return l.join(QLatin1Char('\n'));
    };
    const QString range = joinLines(first, last);
    const int neighbour = up ? first - 1 : last + 1;
    const QString other = document()->findBlockByNumber(neighbour).text();

    const int from = document()->findBlockByNumber(up ? neighbour : first).position();
    QTextBlock endBlk = document()->findBlockByNumber(up ? last : neighbour);
    const int to = endBlk.position() + endBlk.length() - 1;

    QTextCursor tc(document());
    tc.beginEditBlock();
    tc.setPosition(from);
    tc.setPosition(to, QTextCursor::KeepAnchor);
    tc.insertText(up ? range + QLatin1Char('\n') + other : other + QLatin1Char('\n') + range);
    tc.endEditBlock();

    const int newFirst = up ? first - 1 : first + 1;
    const int newLast = up ? last - 1 : last + 1;
    if (hadSel) {
        selectWholeBlocks(newFirst, newLast);
    } else {
        QTextBlock blk = document()->findBlockByNumber(newFirst);
        QTextCursor c(document());
        c.setPosition(blk.position() + qMin(col, qMax(0, blk.length() - 1)));
        setTextCursor(c);
    }
}

void CodeEditor::duplicateLines() {
    int first, last;
    const bool hadSel = lineRange(first, last);
    const int col = textCursor().positionInBlock();
    QStringList l;
    for (int i = first; i <= last; ++i) l << document()->findBlockByNumber(i).text();

    QTextBlock endBlk = document()->findBlockByNumber(last);
    QTextCursor tc(document());
    tc.setPosition(endBlk.position() + endBlk.length() - 1);
    tc.insertText(QLatin1Char('\n') + l.join(QLatin1Char('\n')));

    const int n = last - first + 1;
    if (hadSel) {
        selectWholeBlocks(first + n, last + n);
    } else {
        QTextBlock blk = document()->findBlockByNumber(first + n);
        QTextCursor c(document());
        c.setPosition(blk.position() + qMin(col, qMax(0, blk.length() - 1)));
        setTextCursor(c);
    }
}

void CodeEditor::addBracketMatch(QList<QTextEdit::ExtraSelection>& selections) {
    static const QString opens = QStringLiteral("{[(");
    static const QString closes = QStringLiteral("}])");
    QTextDocument* doc = document();
    const int cur = textCursor().position();

    int pos = -1;
    for (int cand : {cur - 1, cur}) {
        if (cand < 0 || cand >= doc->characterCount() - 1) continue;
        const QChar c = doc->characterAt(cand);
        if (!opens.contains(c) && !closes.contains(c)) continue;
        if (cand > 0 && doc->characterAt(cand - 1) == QLatin1Char('\\')) continue; // escaped
        pos = cand;
        break;
    }
    if (pos < 0) return;

    const QChar ch = doc->characterAt(pos);
    const bool forward = opens.contains(ch);
    const QChar target = forward ? closes[opens.indexOf(ch)] : opens[closes.indexOf(ch)];
    const int limit = 50000;
    int depth = 0, match = -1;
    const int total = doc->characterCount() - 1;
    for (int i = pos, steps = 0; i >= 0 && i < total && steps < limit; i += forward ? 1 : -1, ++steps) {
        const QChar c = doc->characterAt(i);
        if (i > 0 && doc->characterAt(i - 1) == QLatin1Char('\\')) continue;
        if (c == ch) ++depth;
        else if (c == target && --depth == 0) { match = i; break; }
    }

    auto mark = [&](int p, const QColor& bg) {
        QTextEdit::ExtraSelection sel;
        sel.format.setBackground(bg);
        sel.cursor = QTextCursor(doc);
        sel.cursor.setPosition(p);
        sel.cursor.setPosition(p + 1, QTextCursor::KeepAnchor);
        selections.append(sel);
    };
    if (match >= 0) {
        const QColor ok(0x3a, 0x3a, 0x44);
        mark(pos, ok);
        mark(match, ok);
    } else {
        mark(pos, QColor(0x6b, 0x2b, 0x2b));
    }
}

bool CodeEditor::handleEditingKey(QKeyEvent* event) {
    const Qt::KeyboardModifiers mods = event->modifiers();
    const int key = event->key();
    QTextCursor tc = textCursor();

    // Line operations
    if ((mods & Qt::ControlModifier) && !(mods & Qt::AltModifier) && key == Qt::Key_Slash) {
        toggleComment();
        return true;
    }
    if ((mods & Qt::ControlModifier) && (mods & Qt::ShiftModifier) && key == Qt::Key_D) {
        duplicateLines();
        return true;
    }
    if ((mods & Qt::AltModifier) && !(mods & Qt::ControlModifier) && (key == Qt::Key_Up || key == Qt::Key_Down)) {
        moveLines(key == Qt::Key_Up);
        return true;
    }

    // Tab / Shift+Tab indentation
    if (!(mods & Qt::ControlModifier)) {
        if (key == Qt::Key_Backtab || (key == Qt::Key_Tab && (mods & Qt::ShiftModifier))) {
            indentSelection(false);
            return true;
        }
        if (key == Qt::Key_Tab && tc.hasSelection()
            && tc.document()->findBlock(tc.selectionStart()) != tc.document()->findBlock(tc.selectionEnd())) {
            indentSelection(true);
            return true;
        }
    }

    // Smart Enter
    if ((key == Qt::Key_Return || key == Qt::Key_Enter) && !(mods & (Qt::ControlModifier | Qt::ShiftModifier))) {
        if (tc.hasSelection()) return false;
        const QString line = tc.block().text();
        const int pos = tc.positionInBlock();
        const QString before = line.left(pos);
        const QString after = line.mid(pos);
        int n = 0;
        while (n < before.size() && before[n].isSpace()) ++n;
        const QString indent = before.left(n);
        const QString beforeTrim = before.trimmed();

        static const QRegularExpression beginRe(
            QStringLiteral(R"(^\\begin\{([A-Za-z*]+)\}(\{[^}]*\}|\[[^\]]*\])*$)"));
        static const QRegularExpression itemRe(QStringLiteral(R"(^\\item(\s|\[|$))"));

        tc.beginEditBlock();
        const auto bm = beginRe.match(beforeTrim);
        if (bm.hasMatch() && after.trimmed().isEmpty() && bm.captured(1) != QLatin1String("document")) {
            const QString env = bm.captured(1);
            const bool isList = env == QLatin1String("itemize") || env == QLatin1String("enumerate")
                             || env == QLatin1String("description");
            const QString endTag = QStringLiteral("\\end{%1}").arg(env);
            const QTextBlock next = tc.block().next();
            const bool hasEnd = next.isValid() && next.text().trimmed() == endTag;
            tc.insertText(QLatin1Char('\n') + indent + QLatin1Char('\t') + (isList ? QStringLiteral("\\item ") : QString()));
            const int caret = tc.position();
            if (!hasEnd) tc.insertText(QLatin1Char('\n') + indent + endTag);
            tc.setPosition(caret);
        } else if (itemRe.match(beforeTrim).hasMatch()) {
            if (beforeTrim == QLatin1String("\\item") && after.trimmed().isEmpty()) {
                // Empty item + Enter: leave the list
                tc.movePosition(QTextCursor::StartOfBlock, QTextCursor::KeepAnchor);
                tc.insertText(indent.left(qMax(0, indent.size() - 1)));
                tc.insertText(QStringLiteral("\n") + indent.left(qMax(0, indent.size() - 1)));
            } else {
                tc.insertText(QLatin1Char('\n') + indent + QStringLiteral("\\item "));
            }
        } else if (beforeTrim.endsWith(QLatin1Char('{')) && after.startsWith(QLatin1Char('}'))) {
            tc.insertText(QLatin1Char('\n') + indent + QLatin1Char('\t'));
            const int caret = tc.position();
            tc.insertText(QLatin1Char('\n') + indent);
            tc.setPosition(caret);
        } else {
            tc.insertText(QLatin1Char('\n') + indent);
        }
        tc.endEditBlock();
        setTextCursor(tc);
        ensureCursorVisible();
        return true;
    }

    // Auto-pairing and skipping closers
    const QString text = event->text();
    if (text.size() == 1 && !(mods & (Qt::ControlModifier | Qt::AltModifier))) {
        const QChar c = text[0];
        const QString line = tc.block().text();
        const int pos = tc.positionInBlock();
        const QChar prev = pos > 0 ? line[pos - 1] : QChar();
        const QChar next = pos < line.size() ? line[pos] : QChar();
        const bool escaped = prev == QLatin1Char('\\');

        static const QString openers = QStringLiteral("{[(");
        static const QString closers = QStringLiteral("}])");

        if (c == QLatin1Char('{') || c == QLatin1Char('[') || c == QLatin1Char('(') || c == QLatin1Char('$')) {
            const QChar close = c == QLatin1Char('$') ? c : closers[openers.indexOf(c)];
            if (tc.hasSelection()) {
                const QString sel = tc.selectedText();
                tc.insertText(QString(c) + sel + close);
                setTextCursor(tc);
                return true;
            }
            if (c == QLatin1Char('$')) {
                if (escaped) return false;
                if (next == QLatin1Char('$')) {   // skip over closing $
                    tc.movePosition(QTextCursor::Right);
                    setTextCursor(tc);
                    return true;
                }
            } else if (escaped) {
                return false;
            }
            if (next.isNull() || next.isSpace() || closers.contains(next) || next == QLatin1Char('$')) {
                tc.beginEditBlock();
                tc.insertText(QString(c) + close);
                tc.movePosition(QTextCursor::Left);
                tc.endEditBlock();
                setTextCursor(tc);
                return true;
            }
            return false;
        }
        if (closers.contains(c) && next == c && !tc.hasSelection()) {
            tc.movePosition(QTextCursor::Right);
            setTextCursor(tc);
            return true;
        }
    }

    // Backspace inside an empty pair removes both
    if (key == Qt::Key_Backspace && !(mods & (Qt::ControlModifier | Qt::AltModifier)) && !tc.hasSelection()) {
        const QString line = tc.block().text();
        const int pos = tc.positionInBlock();
        if (pos > 0 && pos < line.size()) {
            const QChar p = line[pos - 1], n = line[pos];
            const bool pair = (p == QLatin1Char('{') && n == QLatin1Char('}')) || (p == QLatin1Char('[') && n == QLatin1Char(']'))
                           || (p == QLatin1Char('(') && n == QLatin1Char(')')) || (p == QLatin1Char('$') && n == QLatin1Char('$'));
            if (pair && !(pos > 1 && line[pos - 2] == QLatin1Char('\\'))) {
                tc.beginEditBlock();
                tc.deleteChar();
                tc.deletePreviousChar();
                tc.endEditBlock();
                setTextCursor(tc);
                return true;
            }
        }
    }
    return false;
}

void CodeEditor::keyPressEvent(QKeyEvent* event) {
    // Pass Ctrl+Tab / Ctrl+Shift+Tab / PageUp / PageDown to window for tab switching
    if (event->modifiers() & Qt::ControlModifier) {
        if (event->key() == Qt::Key_Tab || event->key() == Qt::Key_Backtab ||
            event->key() == Qt::Key_PageDown || event->key() == Qt::Key_PageUp) {
            event->ignore();
            return;
        }
    }

    // 1. Compile Shortcut: Ctrl+Enter / Return
    if ((event->modifiers() & Qt::ControlModifier) && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        emit compileRequested();
        event->accept();
        return;
    }

    // 2. Save Shortcut: Ctrl+S
    if ((event->modifiers() & Qt::ControlModifier) && event->key() == Qt::Key_S) {
        emit saveRequested();
        event->accept();
        return;
    }

    // 3. Locate in PDF: Ctrl+Alt+J
    if ((event->modifiers() & Qt::ControlModifier) && (event->modifiers() & Qt::AltModifier) && event->key() == Qt::Key_J) {
        emit syncForwardRequested(currentLineNumber());
        event->accept();
        return;
    }

    // Completer popup handling
    if (m_completer && m_completer->popup()->isVisible()) {
        switch (event->key()) {
        case Qt::Key_Enter:
        case Qt::Key_Return:
        case Qt::Key_Escape:
        case Qt::Key_Tab:
        case Qt::Key_Backtab:
            event->ignore();
            return;
        default:
            break;
        }
    }

    bool isShortcut = ((event->modifiers() & Qt::ControlModifier) && event->key() == Qt::Key_Space);
    if (!isShortcut && handleEditingKey(event)) {
        event->accept();
        if (m_completer) m_completer->popup()->hide();
        return;
    }
    if (!m_completer || !isShortcut) {
        QPlainTextEdit::keyPressEvent(event);
    }

    const bool ctrlOrShift = event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
    if (!m_completer || (ctrlOrShift && event->text().isEmpty())) {
        return;
    }

    const bool hasModifier = (event->modifiers() != Qt::NoModifier) && !ctrlOrShift;
    const QString completionPrefix = textUnderCursor();

    if (!isShortcut && (hasModifier || event->text().isEmpty() || completionPrefix.length() < 2)) {
        m_completer->popup()->hide();
        return;
    }

    if (completionPrefix != m_completer->completionPrefix()) {
        m_completer->setCompletionPrefix(completionPrefix);
        m_completer->popup()->setCurrentIndex(m_completer->completionModel()->index(0, 0));
    }
    if (m_completer->completionCount() == 0) {
        m_completer->popup()->hide();
        return;
    }

    QRect cr = cursorRect();
    cr.setWidth(m_completer->popup()->sizeHintForColumn(0)
                + m_completer->popup()->verticalScrollBar()->sizeHint().width());
    m_completer->complete(cr);
}

void CodeEditor::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    } else {
        QPlainTextEdit::dragEnterEvent(event);
    }
}

void CodeEditor::dragMoveEvent(QDragMoveEvent* event) {
    if (event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    } else {
        QPlainTextEdit::dragMoveEvent(event);
    }
}

void CodeEditor::dropEvent(QDropEvent* event) {
    if (event->mimeData()->hasUrls()) {
        for (const QUrl& url : event->mimeData()->urls()) {
            QString srcPath = url.toLocalFile();
            QFileInfo fi(srcPath);
            QString ext = fi.suffix().toLower();
            if (ext == QStringLiteral("png") || ext == QStringLiteral("jpg") || 
                ext == QStringLiteral("jpeg") || ext == QStringLiteral("pdf")) {
                
                QString destDir = m_projectPath + QStringLiteral("/figures");
                QDir().mkpath(destDir);
                QString targetPath = destDir + QStringLiteral("/") + fi.fileName();
                QFile::copy(srcPath, targetPath);

                QString figSnippet = QStringLiteral(
                    "\n\\begin{figure}[htbp]\n"
                    "\t\\centering\n"
                    "\t\\includegraphics[width=0.8\\linewidth]{figures/%1}\n"
                    "\t\\caption{%2}\n"
                    "\t\\label{fig:%3}\n"
                    "\\end{figure}\n"
                ).arg(fi.fileName(), fi.baseName(), fi.baseName());

                textCursor().insertText(figSnippet);
                emit fileDropped(targetPath);
            }
        }
        event->acceptProposedAction();
    } else {
        QPlainTextEdit::dropEvent(event);
    }
}
