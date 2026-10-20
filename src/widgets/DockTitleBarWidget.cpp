#include "DockTitleBarWidget.h"
#include <QHBoxLayout>
#include <QIcon>
#include <QStyle>

DockTitleBarWidget::DockTitleBarWidget(const QString& title, const QIcon& icon, QDockWidget* dockWidget, QWidget* parent)
    : QWidget(parent ? parent : dockWidget)
    , m_dock(dockWidget)
{
    setObjectName(QStringLiteral("dockTitleBar"));
    setFixedHeight(28);

    auto* layout = new QHBoxLayout(this);
    layout->setContentsMargins(10, 0, 6, 0);
    layout->setSpacing(6);

    // Title Icon
    m_iconLabel = new QLabel(this);
    if (!icon.isNull()) {
        m_iconLabel->setPixmap(icon.pixmap(14, 14));
        layout->addWidget(m_iconLabel);
    }

    // Title Text
    m_titleLabel = new QLabel(title.toUpper(), this);
    m_titleLabel->setObjectName(QStringLiteral("dockTitleText"));
    layout->addWidget(m_titleLabel);

    layout->addStretch();

    // Float / Detach Button
    m_btnFloat = new QPushButton(this);
    m_btnFloat->setObjectName(QStringLiteral("dockBarBtn"));
    m_btnFloat->setIcon(QIcon(QStringLiteral(":/icons/external.svg")));
    m_btnFloat->setIconSize(QSize(12, 12));
    m_btnFloat->setFixedSize(22, 22);
    m_btnFloat->setToolTip(QStringLiteral("Detach Window (Float onto desktop or second monitor)"));
    connect(m_btnFloat, &QPushButton::clicked, this, &DockTitleBarWidget::onFloatClicked);
    layout->addWidget(m_btnFloat);

    // Close Button
    m_btnClose = new QPushButton(this);
    m_btnClose->setObjectName(QStringLiteral("dockBarCloseBtn"));
    m_btnClose->setIcon(QIcon(QStringLiteral(":/icons/window-close.svg")));
    m_btnClose->setIconSize(QSize(10, 10));
    m_btnClose->setFixedSize(22, 22);
    m_btnClose->setToolTip(QStringLiteral("Hide Panel"));
    connect(m_btnClose, &QPushButton::clicked, this, [this]() {
        if (m_dock) {
            m_dock->close();
        }
        emit closed();
    });
    layout->addWidget(m_btnClose);

    if (m_dock) {
        connect(m_dock, &QDockWidget::topLevelChanged, this, &DockTitleBarWidget::onTopLevelChanged);
        onTopLevelChanged(m_dock->isFloating());
    }
}

void DockTitleBarWidget::setTitle(const QString& title) {
    m_titleLabel->setText(title.toUpper());
}

void DockTitleBarWidget::onFloatClicked() {
    if (m_dock) {
        m_dock->setFloating(!m_dock->isFloating());
    }
    emit floatToggled();
}

void DockTitleBarWidget::onTopLevelChanged(bool topLevel) {
    if (topLevel) {
        m_btnFloat->setToolTip(QStringLiteral("Dock back into main window"));
        m_btnFloat->setIcon(QIcon(QStringLiteral(":/icons/window-restore.svg")));
    } else {
        m_btnFloat->setToolTip(QStringLiteral("Detach Window (Float onto desktop or second monitor)"));
        m_btnFloat->setIcon(QIcon(QStringLiteral(":/icons/external.svg")));
    }
}
