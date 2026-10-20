#pragma once

#include <QWidget>
#include <QTreeView>
#include <QFileSystemModel>
#include <QPushButton>
#include <QLabel>
#include <QMenu>

class ProjectTreeWidget : public QWidget {
    Q_OBJECT

public:
    explicit ProjectTreeWidget(QWidget* parent = nullptr);
    ~ProjectTreeWidget() override = default;

    void setRootPath(const QString& path);
    QString rootPath() const { return m_rootPath; }
    QString currentFilePath() const;

signals:
    void fileSelected(const QString& filePath);
    void fileCreated(const QString& filePath);
    void openDirectoryRequested();

private slots:
    void onItemClicked(const QModelIndex& index);
    void showContextMenu(const QPoint& pos);
    void createNewFile();
    void createNewFolder();
    void deleteSelected();
    void renameSelected();
    void revealInExplorer();
    void refreshTree();

private:
    void setupUi();

    QString m_rootPath;
    QTreeView* m_treeView = nullptr;
    QFileSystemModel* m_fileModel = nullptr;
    QLabel* m_lblTitle = nullptr;
    QPushButton* m_btnNewFile = nullptr;
    QPushButton* m_btnRefresh = nullptr;
};
