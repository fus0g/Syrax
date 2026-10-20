#include <QApplication>
#include <QFile>
#include <QIcon>
#include "MainWindow.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Syrax"));
    app.setOrganizationName(QStringLiteral("SyraxStudio"));
    app.setApplicationVersion(QStringLiteral("1.0.0"));

    // VS Code Windows default workbench font stack: Segoe WPC, Segoe UI, sans-serif
    QFont appFont(QStringLiteral("Segoe UI"));
    appFont.setFamilies({
        QStringLiteral("Segoe WPC"),
        QStringLiteral("Segoe UI"),
        QStringLiteral("sans-serif")
    });
    appFont.setStyleStrategy(QFont::PreferAntialias);
    appFont.setPixelSize(12);
    app.setFont(appFont);

    // Apply Global Syrax Dark Stylesheet
    QFile qssFile(QStringLiteral(":/syrax.qss"));
    if (qssFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(qssFile.readAll()));
    }

    QString initialPath;
    if (argc > 1) {
        initialPath = QString::fromLocal8Bit(argv[1]);
    }

    MainWindow window(initialPath);
    window.show();

    return app.exec();
}
