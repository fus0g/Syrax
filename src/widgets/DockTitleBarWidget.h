#pragma once

#include <QWidget>
#include <QLabel>
#include <QPushButton>
#include <QDockWidget>

class DockTitleBarWidget : public QWidget {
    Q_OBJECT

public:
    explicit DockTitleBarWidget(const QString& title, const QIcon& icon, QDockWidget* dockWidget, QWidget* parent = nullptr);
    ~DockTitleBarWidget() override = default;

    void setTitle(const QString& title);

signals:
    void floatToggled();
    void closed();

private slots:
    void onFloatClicked();
    void onTopLevelChanged(bool topLevel);

private:
    QDockWidget* m_dock = nullptr;
    QLabel* m_iconLabel = nullptr;
    QLabel* m_titleLabel = nullptr;
    QPushButton* m_btnFloat = nullptr;
    QPushButton* m_btnClose = nullptr;
};
