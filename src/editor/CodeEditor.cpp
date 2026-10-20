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
        QColor lineColor = QColor(QStringLiteral("#181926"));
        selection.format.setBackground(lineColor);
        selection.format.setProperty(QTextFormat::FullWidthSelection, true);
        selection.cursor = textCursor();
        selection.cursor.clearSelection();
        extraSelections.append(selection);
    }

    setExtraSelections(extraSelections);

    QTextCursor tc = textCursor();
    emit cursorInfoChanged(tc.blockNumber() + 1, tc.positionInBlock() + 1);
}

void CodeEditor::lineNumberAreaPaintEvent(QPaintEvent* event) {
    QPainter painter(m_lineNumberArea);
    painter.fillRect(event->rect(), QColor(QStringLiteral("#0f1017")));

    QTextBlock block = firstVisibleBlock();
    int blockNumber = block.blockNumber();
    int top = qRound(blockBoundingGeometry(block).translated(contentOffset()).top());
    int bottom = top + qRound(blockBoundingRect(block).height());
    int currentLine = textCursor().blockNumber();

    while (block.isValid() && top <= event->rect().bottom()) {
        if (block.isVisible() && bottom >= event->rect().top()) {
            QString number = QString::number(blockNumber + 1);
            if (blockNumber == currentLine) {
                painter.setPen(QColor(QStringLiteral("#FFC799")));
                QFont boldF = painter.font();
                boldF.setBold(true);
                painter.setFont(boldF);
            } else {
                painter.setPen(QColor(QStringLiteral("#5A6478")));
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
    QTextCursor tc = textCursor();
    tc.select(QTextCursor::WordUnderCursor);
    return tc.selectedText();
}

void CodeEditor::insertCompletion(const QString& completion) {
    if (m_completer->widget() != this) return;

    QTextCursor tc = textCursor();
    int extra = completion.length() - m_completer->completionPrefix().length();
    tc.movePosition(QTextCursor::Left);
    tc.movePosition(QTextCursor::EndOfWord);
    tc.insertText(completion.right(extra));
    setTextCursor(tc);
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
    if (!m_completer || !isShortcut) {
        QPlainTextEdit::keyPressEvent(event);
    }

    const bool ctrlOrShift = event->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier);
    if (!m_completer || (ctrlOrShift && event->text().isEmpty())) {
        return;
    }

    static QString eow(QStringLiteral("~!@#$%^&*()_+{}|:\"<>?,./;'[]\\-="));
    bool hasModifier = (event->modifiers() != Qt::NoModifier) && !ctrlOrShift;
    QString completionPrefix = textUnderCursor();

    if (!isShortcut && (hasModifier || event->text().isEmpty() || completionPrefix.length() < 2
                        || eow.contains(event->text().right(1)))) {
        m_completer->popup()->hide();
        return;
    }

    if (completionPrefix != m_completer->completionPrefix()) {
        m_completer->setCompletionPrefix(completionPrefix);
        m_completer->popup()->setCurrentIndex(m_completer->completionModel()->index(0, 0));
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
