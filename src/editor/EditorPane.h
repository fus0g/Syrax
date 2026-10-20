#pragma once

#include <QWidget>
#include <QTabBar>
#include <QStackedWidget>
#include <QLabel>
#include <QList>
#include <QIcon>
#include "CodeEditor.h"
#include "ImageViewerWidget.h"
#include "../preview/PdfPreviewWidget.h"

enum class TabContentType {
    Text,
    Image,
    Pdf
};

struct EditorTabItem {
    QString filePath;
    QString fileName;
    TabContentType type = TabContentType::Text;
    QWidget* widget = nullptr;
    CodeEditor* editor = nullptr;
    ImageViewerWidget* imageViewer = nullptr;
    PdfPreviewWidget* pdfPreview = nullptr;
    bool isModified = false;
};

class EditorPane : public QWidget {
    Q_OBJECT

public:
    explicit EditorPane(QWidget* parent = nullptr);
    ~EditorPane() override = default;

    // Open & Tab Management
    bool openFile(const QString& fullPath, const QString& projectRoot);
    bool openText(const QString& fullPath, const QString& projectRoot);
    bool openPdf(const QString& fullPath, const QString& projectRoot);
    bool openImage(const QString& fullPath, const QString& projectRoot);

    bool closeTab(int index);
    bool closeCurrentTab();
    void closeOtherTabs(int keepIndex);
    void closeTabsToRight(int fromIndex);
    void closeAllTabs();

    void nextTab();
    void prevTab();

    // Saving
    bool saveFile(int index);
    bool saveCurrentFile();
    bool saveAllFiles();

    // Accessors
    CodeEditor* currentEditor() const;
    CodeEditor* editor() const { return currentEditor(); }
    ImageViewerWidget* imageViewer() const;
    PdfPreviewWidget* pdfPreview() const;

    QString currentFilePath() const;
    bool hasOpenFiles() const { return !m_tabs.isEmpty(); }
    int tabCount() const { return m_tabs.size(); }
    int currentTabIndex() const { return m_tabBar ? m_tabBar->currentIndex() : -1; }
    QString filePathAt(int index) const;
    bool isModifiedAt(int index) const;

    bool isPdf() const;
    bool isImage() const;

    void setProjectRoot(const QString& root);
    void updateCitationsFromBib(const QString& bibContent);

    // Breadcrumb & file info
    void updateActiveTabInfo();

signals:
    void insertLatexSnippet(const QString& snippet);
    void currentFileChanged(const QString& filePath);
    void fileModifiedChanged(const QString& filePath, bool isModified);
    void cursorInfoChanged(int line, int col);
    void textChanged();
    void compileRequested();
    void saveRequested();
    void syncForwardRequested(int line);
    void syncBackwardRequested(int page, double x, double y);
    void newFileRequested();

public slots:
    void showEditor();
    void showVisualPdf();
    void showImageViewer();

private slots:
    void onTabCurrentChanged(int index);
    void onTabBarContextMenuRequested(const QPoint& pos);

protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void setupUi();
    void updatePlaceholderVisibility();
    void updateTabDisplay(int index);
    QIcon getFileIcon(const QString& filePath) const;

    QTabBar* m_tabBar = nullptr;
    QWidget* m_breadcrumbBar = nullptr;
    QLabel* m_fileIcon = nullptr;
    QLabel* m_breadcrumb = nullptr;

    QStackedWidget* m_stack = nullptr;
    QWidget* m_emptyPlaceholder = nullptr;
    QList<EditorTabItem> m_tabs;

    QString m_projectRoot;
    QString m_cachedBibContent;
};
