#include "core/Download.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTime>
#include <QTimer>
#include <algorithm>
#include <cmath>

#include "core/AppLog.h"
#include "core/FileNamer.h"

Download::Download(const DownloadRecord& r, QObject* parent)
    : QObject(parent), rec(r)
{
    setSegmentsFromResumeData();
}

double Download::progress() const
{
    if (rec.state == Completed)
        return 1.0;
    if (rec.total <= 0)
        return -1.0;
    return qBound(0.0, double(rec.received) / double(rec.total), 1.0);
}

qint64 Download::eta() const
{
    if (!running() || m_speed < 1 || rec.total <= 0)
        return -1;
    return qint64(double(rec.total - rec.received) / m_speed);
}

QString Download::stateText() const
{
    switch (rec.state) {
    case Queued: return waitingForSchedule() ? tr("Scheduled") : waitingForPriority() ? tr("Waiting for higher priority") : tr("Queued");
    case Starting: return tr("Connecting");
    case Downloading: return tr("Downloading");
    case Paused: return tr("Paused");
    case Error: return tr("Error");
    case Completed: return tr("Completed");
    }
    return {};
}

QString Download::category() const
{
    return rec.contentCategory.isEmpty() ? FileNamer::category(rec.title) : rec.contentCategory;
}

QVariantList Download::segments() const
{
    QVariantList out;
    if (rec.state == Completed) {
        out.append(QVariant(QVariantList{0.0, 1.0}));
        return out;
    }
    for (qsizetype i = 0; i + 1 < m_runs.size(); i += 2)
        out.append(QVariant(QVariantList{double(m_runs[i]) / kBarCells, double(m_runs[i + 1]) / kBarCells}));
    return out;
}

QList<int> Download::barRuns(const QList<qint64>& segs, qint64 total)
{
    QList<int> runs;
    if (total <= 0)
        return runs;
    // Each written part as cells [from, to) on the bar, rounded outwards so tiny parts still show.
    std::vector<std::pair<int, int>> cells;
    cells.reserve(size_t(segs.size() / 3));
    const double scale = double(kBarCells) / double(total);
    for (qsizetype i = 0; i + 2 < segs.size(); i += 3) {
        const qint64 b = segs[i], d = segs[i + 2];
        if (d <= 0)
            continue;
        const int from = qBound(0, int(double(b) * scale), kBarCells);
        const int to = qBound(from + 1, int(std::ceil(double(b + d) * scale)), kBarCells);
        cells.emplace_back(from, to);
    }
    std::sort(cells.begin(), cells.end());
    // Join touching runs; while there are too many, also bridge the smallest gaps.
    for (int gap = 0;; gap = gap ? gap * 2 : 1) {
        runs.clear();
        for (const auto& [from, to] : cells) {
            if (!runs.isEmpty() && from <= runs.last() + gap)
                runs.last() = qMax(runs.last(), to);
            else
                runs << from << to;
        }
        if (runs.size() / 2 <= kMaxRuns)
            return runs;
    }
}

void Download::updateRuns()
{
    QList<int> runs = barRuns(m_segs, rec.total);
    if (runs != m_runs) {
        m_runs = std::move(runs);
        emit segmentsChanged();
    }
}

void Download::setState(State s, const QString& error)
{
    const bool changedState = rec.state != s;
    const bool completedChanged = changedState && (s == Completed || rec.state == Completed);
    rec.state = s;
    if (s == Error)
        rec.lastError = error;
    else if (s != Completed)
        rec.lastError.clear();
    if (!running())
        clearLive();
    emit changed();
    if (completedChanged)
        emit segmentsChanged(); // a finished download shows a full bar
    if (changedState)
        emit stateChanged();
}

void Download::setTitle(const QString& title)
{
    if (rec.title == title)
        return;
    rec.title = title;
    emit changed();
    emit titleChanged();
    emit categoryChanged();
}

double Download::ratio() const
{
    const qint64 base = rec.total > 0 ? rec.total : rec.received;
    return base > 0 ? double(m_uploaded) / double(base) : 0.0;
}

void Download::setSeeding(bool on)
{
    if (m_seeding == on)
        return;
    m_seeding = on;
    if (!on) {
        m_uploadSpeed = 0;
        m_peers = m_seeds = 0;
    }
    emit changed();
}

void Download::applyStats(const TaskStats& st)
{
    if (!st.files.isEmpty()) {
        m_files = st.files;
        emit filesChanged();
        const QString cat = m_files.size() > 1 ? FileNamer::categoryOfFiles(m_files) : QString();
        if (cat != rec.contentCategory) {
            rec.contentCategory = cat;
            emit changed();
            emit categoryChanged();
        }
    }
    m_uploadSpeed = st.uploadSpeed;
    m_uploaded = qMax(m_uploaded, st.uploaded);
    m_seeds = st.seeds;
    m_peers = st.peers;
    if (completed()) { // still seeding after completion
        m_seeding = st.seeding;
        emit changed();
        return;
    }
    if (!running())
        return;
    if (st.total >= 0)
        rec.total = st.total;
    rec.received = st.received;
    m_speed = st.speed;
    m_connections = st.connections;
    m_segs = st.segments;
    updateRuns();
    if (rec.state == Starting && st.received > 0) {
        rec.state = Downloading;
        emit stateChanged();
    }
    emit changed();
}

void Download::setSegmentsFromResumeData()
{
    m_segs.clear();
    const QJsonObject o = QJsonDocument::fromJson(rec.resumeData).object();
    for (const auto& v : o.value(QStringLiteral("segments")).toArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() == 3)
            m_segs << a[0].toInteger() << a[1].toInteger() << a[2].toInteger();
    }
    updateRuns();
}

void Download::clearLive()
{
    m_speed = 0;
    m_connections = 0;
}

QObject* Download::logModel()
{
    if (!m_logModel)
        m_logModel = new LogModel(m_log, this);
    return m_logModel;
}

void Download::addLog(const QString& line)
{
    const QString stamped = QTime::currentTime().toString(QStringLiteral("HH:mm:ss")) + QStringLiteral("  ") + line;
    m_log.append(stamped);
    AppLog::write(QStringLiteral("#%1 %2").arg(rec.id).arg(line)); // the app-wide log (Report a problem)
    if (m_log.size() > kMaxLogLines)
        m_log.removeFirst();
    if (m_logModel)
        m_logModel->append(stamped, kMaxLogLines);
    // The log view rebuilds its list on every change: a burst of lines is one change.
    if (!m_logPending) {
        m_logPending = true;
        QTimer::singleShot(250, this, [this] {
            m_logPending = false;
            emit logChanged();
        });
    }
}
