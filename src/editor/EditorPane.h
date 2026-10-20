#pragma once

#include <QWidget>
#include <QLabel>
#include "CodeEditor.h"

class EditorPane : public QWidget {
    Q_OBJECT

public:
    explicit EditorPane(QWidget* parent = nullptr);
    ~EditorPane() override = default;

    CodeEditor* editor() const { return m_editor; }
    void setFilePath(const QString& fullPath, const QString& projectRoot);

private:
    void setupUi();

    CodeEditor* m_editor = nullptr;
    QLabel* m_fileIcon = nullptr;
    QLabel* m_breadcrumb = nullptr;
};
