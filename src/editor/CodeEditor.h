#pragma once

#include <QPlainTextEdit>
#include "LineNumberArea.h"
#include "SyraxHighlighter.h"
#include "LaTeXCompleter.h"

class CodeEditor : public QPlainTextEdit {
    Q_OBJECT

public:
    explicit CodeEditor(QWidget* parent = nullptr);

    void lineNumberAreaPaintEvent(QPaintEvent* event);
    int lineNumberAreaWidth();

    void gotoLine(int line);
    int currentLineNumber() const;
    int currentColumnNumber() const;

    LaTeXCompleter* completer() const { return m_completer; }
    void setProjectPath(const QString& projectPath) { m_projectPath = projectPath; }

signals:
    void compileRequested();
    void saveRequested();
    void syncForwardRequested(int line);
    void fileDropped(const QString& filePath);
    void cursorInfoChanged(int line, int col);

protected:
    void resizeEvent(QResizeEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private slots:
    void updateLineNumberAreaWidth(int newBlockCount);
    void highlightCurrentLine();
    void updateLineNumberArea(const QRect& rect, int dy);
    void insertCompletion(const QString& completion);

private:
    QString textUnderCursor() const;
    bool handleEditingKey(QKeyEvent* event);
    void indentSelection(bool indent);
    void toggleComment();
    void moveLines(bool up);
    void duplicateLines();
    void addBracketMatch(QList<QTextEdit::ExtraSelection>& selections);
    bool lineRange(int& firstBlock, int& lastBlock) const;
    void selectWholeBlocks(int firstBlock, int lastBlock);

    QWidget* m_lineNumberArea = nullptr;
    SyraxHighlighter* m_highlighter = nullptr;
    LaTeXCompleter* m_completer = nullptr;
    QString m_projectPath;
};
