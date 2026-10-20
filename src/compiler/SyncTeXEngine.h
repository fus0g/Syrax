#pragma once

#include <QString>
#include <QList>
#include <QMap>
#include <QRectF>
#include <optional>

struct SyncRecord {
    int fileId = 0;
    int line = 0;
    int page = 1;
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;
};

struct SyncLocation {
    int page = 1;
    double x = 0.0;
    double y = 0.0;
    double width = 100.0;
    double height = 20.0;
};

struct SourceLocation {
    QString file;
    int line = 1;
};

class SyncTeXEngine {
public:
    SyncTeXEngine();

    bool load(const QString& synctexGzPath);
    void clear();

    std::optional<SyncLocation> forwardSync(const QString& sourceFile, int line) const;
    std::optional<SourceLocation> backwardSync(int page, double x, double y) const;

private:
    QString decompressGz(const QString& gzPath) const;
    void parseSyncTeXContent(const QString& content);

    QList<SyncRecord> m_records;
    QMap<int, QString> m_fileMap;
    double m_magnification = 1.0;
    double m_unit = 1.0;
    double m_xOffset = 0.0;
    double m_yOffset = 0.0;
    QString m_loadedPath;
};
