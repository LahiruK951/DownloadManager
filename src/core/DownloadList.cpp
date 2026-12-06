#include "core/DownloadList.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStringConverter>
#include <QUrl>

#include "core/BatchLinks.h"
#include "core/Download.h"
#include "core/FileNamer.h"

namespace DownloadList {
namespace {

QString tr(const char* s) { return QCoreApplication::translate("DownloadList", s); }

const QString kFormat = QStringLiteral("fluxdm-downloads");
constexpr int kMaxUrl = 64 * 1024;
constexpr int kMaxText = 4096;
constexpr int kMaxMirrors = 10;
constexpr int kMaxTags = 50;

bool hasControlChars(const QString& s)
{
    for (const QChar c : s)
        if (c.unicode() < 0x20 || c.unicode() == 0x7f)
            return true;
    return false;
}

bool usableUrl(const QString& u) { return !u.isEmpty() && u.size() <= kMaxUrl && !hasControlChars(u); }

// A string field, or "" when it is missing, not a string, too long or holds control characters.
QString text(const QJsonObject& o, const char* key, int max = kMaxText)
{
    const QJsonValue v = o.value(QLatin1String(key));
    if (!v.isString())
        return {};
    const QString s = v.toString().trimmed();
    return s.size() <= max && !hasControlChars(s) ? s : QString();
}

QString absolutePath(const QString& p)
{
    return !p.isEmpty() && QDir::isAbsolutePath(p) ? QDir::toNativeSeparators(QDir::cleanPath(p)) : QString();
}

QDateTime date(const QJsonObject& o, const char* key)
{
    const QDateTime d = QDateTime::fromString(text(o, key, 64), Qt::ISODate);
    return d.isValid() ? d : QDateTime();
}

QString decode(const QByteArray& data)
{
    const auto enc = QStringConverter::encodingForData(data); // from a BOM (UTF-8/16/32)
    QStringDecoder dec(enc.value_or(QStringConverter::Utf8));
    QString s = dec(data);
    if (s.startsWith(QChar(0xFEFF)))
        s.remove(0, 1);
    return s;
}

bool readEntry(const QJsonValue& v, Entry* e)
{
    if (!v.isObject())
        return false;
    const QJsonObject o = v.toObject();
    const QJsonValue url = o.value(QLatin1String("url"));
    if (!url.isString() || !usableUrl(url.toString().trimmed()))
        return false;
    e->url = url.toString().trimmed();

    static const QRegularExpression moduleRe(QStringLiteral("^[a-z0-9]{1,40}$"));
    e->module = text(o, "module", 40);
    if (!moduleRe.match(e->module).hasMatch())
        e->module.clear();
    e->folder = absolutePath(text(o, "folder"));
    e->filePath = absolutePath(text(o, "filePath"));
    const QString fileName = text(o, "fileName", 1024), title = text(o, "title", 1024);
    e->fileName = fileName.isEmpty() ? QString() : FileNamer::sanitize(fileName);
    e->title = title.isEmpty() ? QString() : FileNamer::sanitize(title);
    e->referrer = text(o, "referrer", kMaxUrl);
    e->userAgent = text(o, "userAgent", 1024);
    e->expectedHash = text(o, "checksum", 1024);
    e->priority = qBound(0, o.value(QLatin1String("priority")).toInt(1), 2);
    e->completed = o.value(QLatin1String("completed")).toBool(false);
    e->size = qMax<qint64>(-1, qint64(o.value(QLatin1String("size")).toDouble(-1)));
    e->added = date(o, "added");
    e->finished = date(o, "finished");

    for (const QJsonValue m : o.value(QLatin1String("mirrors")).toArray()) {
        const QString s = m.toString().trimmed();
        const QUrl u(s);
        const bool web = u.isValid() && (u.scheme() == QLatin1String("http") || u.scheme() == QLatin1String("https")
                                         || u.scheme() == QLatin1String("ftp"));
        if (web && usableUrl(s) && s != e->url && !e->mirrors.contains(s) && e->mirrors.size() < kMaxMirrors)
            e->mirrors << s;
    }
    for (const QJsonValue t : o.value(QLatin1String("tags")).toArray()) {
        const QString name = t.toString().trimmed();
        if (!name.isEmpty() && name.size() <= 100 && !hasControlChars(name) && !e->tags.contains(name, Qt::CaseInsensitive)
            && e->tags.size() < kMaxTags)
            e->tags << name;
    }
    return true;
}

} // namespace

QByteArray write(const QList<Download*>& downloads, const QList<Tag>& tags)
{
    QHash<int, Tag> byId;
    for (const Tag& t : tags)
        byId.insert(t.id, t);
    QSet<int> used;

    QJsonArray items;
    for (const Download* d : downloads) {
        const DownloadRecord& r = d->rec;
        QJsonObject o{{QStringLiteral("url"), r.url},
                      {QStringLiteral("module"), r.moduleUid},
                      {QStringLiteral("folder"), QDir::toNativeSeparators(r.destDir)},
                      {QStringLiteral("title"), r.title},
                      {QStringLiteral("priority"), r.priority},
                      {QStringLiteral("completed"), d->completed()}};
        auto put = [&o](const char* key, const QString& v) {
            if (!v.isEmpty())
                o[QLatin1String(key)] = v;
        };
        put("fileName", r.preferredName);
        put("referrer", r.referrer);
        put("userAgent", r.userAgent);
        put("checksum", r.expectedHash);
        if (r.created.isValid())
            o[QStringLiteral("added")] = r.created.toString(Qt::ISODate);
        if (d->completed()) {
            put("filePath", QDir::toNativeSeparators(r.filePath));
            if (r.finished.isValid())
                o[QStringLiteral("finished")] = r.finished.toString(Qt::ISODate);
            if (r.total >= 0)
                o[QStringLiteral("size")] = double(r.total);
        }
        if (!r.mirrors.isEmpty())
            o[QStringLiteral("mirrors")] = QJsonArray::fromStringList(r.mirrors);
        QJsonArray tagNames;
        for (int id : r.tags)
            if (byId.contains(id)) {
                tagNames.append(byId.value(id).name);
                used.insert(id);
            }
        if (!tagNames.isEmpty())
            o[QStringLiteral("tags")] = tagNames;
        // Not exported: cookies and form data (they belong to a browser session).
        items.append(o);
    }
    QJsonArray tagList;
    for (const Tag& t : tags)
        if (used.contains(t.id))
            tagList.append(QJsonObject{{QStringLiteral("name"), t.name}, {QStringLiteral("color"), t.color}});

    QJsonObject doc{{QStringLiteral("format"), kFormat},
                    {QStringLiteral("version"), kVersion},
                    {QStringLiteral("exported"), QDateTime::currentDateTime().toString(Qt::ISODate)},
                    {QStringLiteral("downloads"), items}};
    if (!tagList.isEmpty())
        doc[QStringLiteral("tags")] = tagList;
    return QJsonDocument(doc).toJson();
}

Parsed read(const QByteArray& data)
{
    Parsed out;
    const QString content = decode(data);
    const QString start = content.trimmed().left(1);

    if (start != QLatin1String("{") && start != QLatin1String("[")) { // a plain list of links
        for (const QString& l : BatchLinks::expandAll(BatchLinks::split(content))) {
            if (!usableUrl(l)) {
                ++out.invalid;
                continue;
            }
            Entry e;
            e.url = l;
            out.entries << e;
        }
        return out;
    }

    QJsonParseError err;
    const QJsonDocument doc = QJsonDocument::fromJson(content.toUtf8(), &err);
    if (err.error != QJsonParseError::NoError) {
        out.error = tr("The file is damaged: %1 (at character %2).").arg(err.errorString()).arg(err.offset);
        return out;
    }
    const QJsonObject root = doc.object();
    if (!doc.isObject() || root.value(QLatin1String("format")).toString() != kFormat) {
        out.error = tr("This is not a FluxDM download list.");
        return out;
    }
    if (!root.value(QLatin1String("downloads")).isArray()) {
        out.error = tr("The download list in the file is missing.");
        return out;
    }
    // Newer versions are read too: whatever this version knows is used, the rest ignored.

    static const QRegularExpression colorRe(QStringLiteral("^#[0-9a-fA-F]{6}$"));
    for (const QJsonValue t : root.value(QLatin1String("tags")).toArray()) {
        const QJsonObject o = t.toObject();
        const QString name = text(o, "name", 100), color = text(o, "color", 16);
        if (!name.isEmpty() && colorRe.match(color).hasMatch())
            out.tagColors.insert(name, color);
    }
    for (const QJsonValue v : root.value(QLatin1String("downloads")).toArray()) {
        Entry e;
        if (readEntry(v, &e))
            out.entries << e;
        else
            ++out.invalid;
    }
    return out;
}

} // namespace DownloadList
