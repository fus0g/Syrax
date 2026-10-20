#pragma once

#include <QDialog>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QLabel>
#include "../editor/SyraxHighlighter.h"

struct TemplateDefinition {
    QString name;
    QString category;
    QString description;
    QString content;
};

class TemplatesDialog : public QDialog {
    Q_OBJECT

public:
    explicit TemplatesDialog(QWidget* parent = nullptr);
    ~TemplatesDialog() override = default;

signals:
    void templateSelected(const QString& content);

private slots:
    void onSelectionChanged(int row);
    void onApplyClicked();

private:
    void setupUi();

    QListWidget* m_listWidget = nullptr;
    QPlainTextEdit* m_previewEdit = nullptr;
    SyraxHighlighter* m_highlighter = nullptr;
    QLabel* m_lblDesc = nullptr;
    QList<TemplateDefinition> m_templates;
};
