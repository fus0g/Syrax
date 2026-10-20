#pragma once

#include <QCompleter>
#include <QStringListModel>
#include <QStringList>

class LaTeXCompleter : public QCompleter {
    Q_OBJECT

public:
    explicit LaTeXCompleter(QObject* parent = nullptr);

    void updateCitationsFromBib(const QString& bibContent);
    void updateLabelsFromText(const QString& docText);

private:
    void rebuildModel();

    QStringListModel* m_model = nullptr;
    QStringList m_baseSnippets;
    QStringList m_citations;
    QStringList m_labels;
};
