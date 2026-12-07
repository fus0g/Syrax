#include "SyncTeXEngine.h"
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStringList>
#include <cmath>
#ifdef SYRAX_QTZLIB
#include <QtZlib/zlib.h>
#else
#include <zlib.h>
#endif

SyncTeXEngine::SyncTeXEngine() = default;

void SyncTeXEngine::clear() {
    m_records.clear();
    m_fileMap.clear();
    m_loadedPath.clear();
}

QString SyncTeXEngine::decompressGz(const QString& gzPath) const {
    QFile file(gzPath);
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QByteArray compressed = file.readAll();
    file.close();

    z_stream strm;
    memset(&strm, 0, sizeof(strm));
    strm.next_in = reinterpret_cast<Bytef*>(compressed.data());
    strm.avail_in = static_cast<uInt>(compressed.size());

    // 16 + MAX_WBITS enables automatic gzip decompression
    if (inflateInit2(&strm, 16 + MAX_WBITS) != Z_OK) {
        return {};
    }

    QByteArray uncompressed;
    char buffer[16384];
    int ret = Z_OK;
    do {
        strm.next_out = reinterpret_cast<Bytef*>(buffer);
        strm.avail_out = sizeof(buffer);
        ret = inflate(&strm, Z_NO_FLUSH);
        if (ret == Z_NEED_DICT || ret == Z_DATA_ERROR || ret == Z_MEM_ERROR) {
            inflateEnd(&strm);
            return {};
        }
        int have = sizeof(buffer) - strm.avail_out;
        uncompressed.append(buffer, have);
    } while (strm.avail_out == 0 && ret != Z_STREAM_END);

    inflateEnd(&strm);
    return QString::fromUtf8(uncompressed);
}

bool SyncTeXEngine::load(const QString& synctexPath) {
    if (m_loadedPath == synctexPath && !m_records.isEmpty()) {
        return true;
    }

    clear();
    QString content;
    if (synctexPath.endsWith(QStringLiteral(".gz"), Qt::CaseInsensitive)) {
        content = decompressGz(synctexPath);
    }
    if (content.isEmpty()) {
        QFile file(synctexPath);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            content = QString::fromUtf8(file.readAll());
        }
    }
    if (content.isEmpty()) {
        return false;
    }

    parseSyncTeXContent(content);
    m_loadedPath = synctexPath;
    return !m_records.isEmpty();
}

void SyncTeXEngine::parseSyncTeXContent(const QString& content) {
    int currentPage = 1;
    m_records.reserve(10000);

    double scale = (m_unit > 0.0 ? m_unit : 1.0) / 65536.0 * (72.0 / 72.27);
    if (m_magnification > 0.0) {
        scale *= m_magnification;
    }

    qsizetype start = 0;
    const qsizetype totalLen = content.size();

    while (start < totalLen) {
        qsizetype nextNewline = content.indexOf(QLatin1Char('\n'), start);
        if (nextNewline == -1) nextNewline = totalLen;

        QStringView line(content.utf16() + start, nextNewline - start);
        if (line.endsWith(QLatin1Char('\r'))) {
            line = line.left(line.size() - 1);
        }
        start = nextNewline + 1;

        if (line.isEmpty() || line.startsWith(QLatin1String("SyncTeX Version:"))) {
            continue;
        }

        // 1. Input file: Input:1:/path/to/main.tex
        if (line.startsWith(QLatin1String("Input:"))) {
            qsizetype secondColon = line.indexOf(QLatin1Char(':'), 6);
            if (secondColon != -1) {
                int tag = line.mid(6, secondColon - 6).toInt();
                QString rawPath = line.mid(secondColon + 1).trimmed().toString();
                m_fileMap.insert(tag, rawPath);
            }
            continue;
        }

        // 2. Magnification & Unit
        if (line.startsWith(QLatin1String("Magnification:"))) {
            m_magnification = line.mid(14).trimmed().toDouble() / 1000.0;
            scale = (m_unit > 0.0 ? m_unit : 1.0) / 65536.0 * (72.0 / 72.27) * (m_magnification > 0.0 ? m_magnification : 1.0);
            continue;
        }
        if (line.startsWith(QLatin1String("Unit:"))) {
            m_unit = line.mid(5).trimmed().toDouble();
            scale = (m_unit > 0.0 ? m_unit : 1.0) / 65536.0 * (72.0 / 72.27) * (m_magnification > 0.0 ? m_magnification : 1.0);
            continue;
        }

        // 3. Page boundary: {1
        if (line.startsWith(QLatin1Char('{'))) {
            currentPage = line.mid(1).toInt();
            continue;
        }

        // 4. Node records: x1,42:150,200:10,20,5
        QChar firstChar = line[0];
        if (firstChar == QLatin1Char('x') || firstChar == QLatin1Char('k') ||
            firstChar == QLatin1Char('h') || firstChar == QLatin1Char('v') ||
            firstChar == QLatin1Char('g') || firstChar == QLatin1Char('r')) {

            qsizetype comma1 = line.indexOf(QLatin1Char(','), 1);
            qsizetype colon1 = line.indexOf(QLatin1Char(':'), 1);
            if (comma1 != -1 && colon1 != -1 && comma1 < colon1) {
                int fileTag = line.mid(1, comma1 - 1).trimmed().toInt();
                int lineNum = line.mid(comma1 + 1, colon1 - (comma1 + 1)).toInt();

                qsizetype comma2 = line.indexOf(QLatin1Char(','), colon1 + 1);
                qsizetype colon2 = line.indexOf(QLatin1Char(':'), colon1 + 1);

                if (comma2 != -1) {
                    double x = line.mid(colon1 + 1, comma2 - (colon1 + 1)).toDouble();
                    double y = (colon2 != -1 ? line.mid(comma2 + 1, colon2 - (comma2 + 1)) : line.mid(comma2 + 1)).toDouble();
                    double w = 100.0;
                    double h = 12.0;

                    if (colon2 != -1) {
                        qsizetype comma3 = line.indexOf(QLatin1Char(','), colon2 + 1);
                        if (comma3 != -1) {
                            w = line.mid(colon2 + 1, comma3 - (colon2 + 1)).toDouble();
                            qsizetype comma4 = line.indexOf(QLatin1Char(','), comma3 + 1);
                            h = (comma4 != -1 ? line.mid(comma3 + 1, comma4 - (comma3 + 1)) : line.mid(comma3 + 1)).toDouble();
                        }
                    }

                    SyncRecord rec;
                    rec.fileId = fileTag;
                    rec.line = lineNum;
                    rec.page = currentPage;
                    rec.x = x * scale;
                    rec.y = y * scale;
                    rec.width = (w > 0.0 ? w : 100.0) * scale;
                    rec.height = (h > 0.0 ? h : 12.0) * scale;

                    m_records.append(rec);
                }
            }
        }
    }
}

std::optional<SyncLocation> SyncTeXEngine::forwardSync(const QString& sourceFile, int line) const {
    if (m_records.isEmpty()) return std::nullopt;

    int targetFileId = -1;
    QString baseName = QFileInfo(sourceFile).fileName();

    for (auto it = m_fileMap.begin(); it != m_fileMap.end(); ++it) {
        if (it.value().endsWith(baseName, Qt::CaseInsensitive)) {
            targetFileId = it.key();
            break;
        }
    }

    const SyncRecord* best = nullptr;
    int minLineDiff = 999999;

    for (const auto& rec : m_records) {
        if (targetFileId != -1 && rec.fileId != targetFileId) continue;

        int diff = std::abs(rec.line - line);
        if (diff < minLineDiff) {
            minLineDiff = diff;
            best = &rec;
            if (diff == 0) break;
        }
    }

    if (best) {
        SyncLocation loc;
        loc.page = best->page;
        loc.x = best->x;
        loc.y = best->y;
        loc.width = best->width > 0.0 ? best->width : 150.0;
        loc.height = best->height > 0.0 ? best->height : 14.0;
        return loc;
    }

    return std::nullopt;
}

std::optional<SourceLocation> SyncTeXEngine::backwardSync(int page, double x, double y) const {
    if (m_records.isEmpty()) return std::nullopt;

    const SyncRecord* best = nullptr;
    double minDistance = 1e9;

    for (const auto& rec : m_records) {
        if (rec.page != page) continue;

        double dx = rec.x - x;
        double dy = rec.y - y;
        double dist = std::sqrt(dx * dx + dy * dy);

        if (dist < minDistance) {
            minDistance = dist;
            best = &rec;
        }
    }

    if (best) {
        QString fileName = m_fileMap.value(best->fileId, QStringLiteral("main.tex"));
        SourceLocation loc;
        loc.file = QFileInfo(fileName).fileName();
        loc.line = best->line;
        return loc;
    }

    return std::nullopt;
}
