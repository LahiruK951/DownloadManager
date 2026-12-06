#pragma once
#include <QRegularExpression>
#include <QStringList>

// FDM "batch download": expands one numeric or letter range per link,
//   https://x.com/img[1-12].jpg   https://x.com/part[001-120].bin   https://x.com/[a-f].txt
namespace BatchLinks {
inline QStringList expand(const QString& link, int maxCount = 1000)
{
    static const QRegularExpression re(QStringLiteral(R"(\[(\d+)-(\d+)\]|\[([a-zA-Z])-([a-zA-Z])\])"));
    const auto m = re.match(link);
    if (!m.hasMatch())
        return {link};
    const QString pre = link.left(m.capturedStart());
    const QString post = link.mid(m.capturedEnd());
    QStringList out;
    if (!m.captured(1).isEmpty()) {
        const QString a = m.captured(1), b = m.captured(2);
        const qint64 from = a.toLongLong(), to = b.toLongLong();
        const int width = (a.startsWith(QLatin1Char('0')) && a.size() > 1) ? int(a.size()) : 0;
        const int step = from <= to ? 1 : -1;
        for (qint64 i = from;; i += step) {
            out << pre + QStringLiteral("%1").arg(i, width, 10, QLatin1Char('0')) + post;
            if (i == to || out.size() >= maxCount)
                break;
        }
    } else {
        const QChar a = m.captured(3).at(0), b = m.captured(4).at(0);
        const int step = a <= b ? 1 : -1;
        for (int c = a.unicode();; c += step) {
            out << pre + QChar(c) + post;
            if (c == b.unicode() || out.size() >= maxCount)
                break;
        }
    }
    return out;
}

inline QStringList expandAll(const QStringList& links, int maxCount = 1000)
{
    QStringList out;
    for (const QString& l : links) {
        out << expand(l, maxCount - int(out.size()));
        if (out.size() >= maxCount)
            break;
    }
    return out;
}

// A word that begins a link: scheme://, magnet:?, file:, a drive path (C:\ or C:/) or a share (\\server).
inline bool startsLink(const QString& word)
{
    static const QRegularExpression re(QStringLiteral(R"(^(?:[a-z][a-z0-9+.\-]*://|magnet:\?|file:|[a-z]:[\\/]|\\\\))"),
                                       QRegularExpression::CaseInsensitiveOption);
    return re.match(word).hasMatch();
}

// Splits pasted, typed or dropped text into links. Line breaks and tabs always separate links;
// a space does too, except inside a link whose words end in a file name:
//   C:\My Torrents\pack.torrent        https://x.com/my file.zip    (one link each)
// The spaces of such a web link are encoded (%20); a local path keeps them. Plain words after
// a link ("https://x.com/a.zip for the docs") stay separate, as before.
inline QStringList split(const QString& text)
{
    static const QRegularExpression breaks(QStringLiteral("[\\r\\n\\t\\f\\v]+"));
    static const QRegularExpression word(QStringLiteral("[^ ]+"));
    static const QRegularExpression fileEnd(QStringLiteral(R"(\.[A-Za-z0-9]{1,10}$)"));
    QStringList out;
    for (const QString& line : text.split(breaks, Qt::SkipEmptyParts)) {
        struct Run { qsizetype from, to; int words; };
        QList<Run> runs; // each starts at a word that begins a link (or at the line's first word)
        for (auto it = word.globalMatch(line); it.hasNext();) {
            const auto m = it.next();
            if (runs.isEmpty() || startsLink(m.captured()))
                runs.append({m.capturedStart(), m.capturedEnd(), 1});
            else {
                runs.last().to = m.capturedEnd();
                ++runs.last().words;
            }
        }
        for (const Run& r : runs) {
            const QString s = line.mid(r.from, r.to - r.from);
            if (r.words > 1 && startsLink(s) && fileEnd.match(s).hasMatch()) {
                const bool web = s.contains(QLatin1String("://")) || s.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive);
                out << (web ? QString(s).replace(QLatin1Char(' '), QLatin1String("%20")) : s);
            } else {
                out << s.split(QLatin1Char(' '), Qt::SkipEmptyParts);
            }
        }
    }
    return out;
}
} // namespace BatchLinks
