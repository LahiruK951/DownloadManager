#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include "core/Tag.h"

class Download;

// "Export downloads…" / "Import downloads…": the FluxDM download list (JSON, format
// "fluxdm-downloads") or a plain text file of links. Reading checks every value, since the
// file may come from another PC or another program.
namespace DownloadList {

inline constexpr int kVersion = 2; // 1: url, folder, title, fileName, referrer, completed, added

struct Entry {
    QString url, module, folder, fileName, title, filePath, referrer, userAgent, expectedHash;
    QStringList mirrors, tags; // tags by name
    int priority = 1;
    qint64 size = -1;
    QDateTime added, finished;
    bool completed = false;
};

struct Parsed {
    QList<Entry> entries;
    QHash<QString, QString> tagColors; // tag name -> "#rrggbb"
    int invalid = 0;                   // entries dropped because they made no sense
    QString error;                     // the file can't be used at all
};

struct ImportResult {
    int added = 0;       // unfinished, added paused
    int completed = 0;   // finished, file still on disk
    int duplicates = 0;  // already in the list
    int unsupported = 0; // no module handles the link
    int missing = 0;     // finished, but the file is gone
};

QByteArray write(const QList<Download*>& downloads, const QList<Tag>& tags);
Parsed read(const QByteArray& data);

} // namespace DownloadList
