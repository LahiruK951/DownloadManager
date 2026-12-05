#pragma once
#include <curl/curl.h>

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QPair>
#include <QThread>
#include <algorithm>
#include <atomic>
#include <deque>
#include <functional>
#include <map>
#include <memory>

#include "core/Types.h"

class HttpTask;

// Single thread driving all HTTP/FTP transfers through one curl_multi handle.
// Public methods are thread-safe; they enqueue commands for the worker loop.
class CurlWorker : public QThread {
    Q_OBJECT
public:
    explicit CurlWorker(QObject* parent = nullptr);
    ~CurlWorker() override;

    void startTask(const TaskParams& params);
    void stopTask(qint64 id);
    void setSpeedLimit(qint64 bytesPerSec);
    void setMaxConnections(int perDownload);
    // Across all downloads to one host (FDM: MaxConnectionsPerServer); 0 = no limit.
    void setMaxConnectionsPerServer(int n);
    void setTaskSpeedLimit(qint64 id, qint64 bytesPerSec);
    // The pool of downloads marked "Ignore traffic rules" (see DownloadEngine::setExemptLimits).
    void setExemptLimits(qint64 bytesPerSec, int perDownload);
    void setTaskExempt(qint64 id, bool exempt);
    QHash<qint64, QByteArray> shutdownAndWait();

    // --- worker-thread only (used by HttpTask). `exempt` picks the pool.
    CURLM* multi() const { return m_multi; }
    bool throttled(bool exempt) const
    {
        return exempt ? m_exLimit > 0 && m_exBucket <= 0 : m_limit > 0 && m_bucket <= 0;
    }
    void consume(bool exempt, qint64 n)
    {
        if (exempt && m_exLimit > 0)
            m_exBucket -= double(n);
        else if (!exempt && m_limit > 0)
            m_bucket -= double(n);
    }
    qint64 nowMs() const { return m_clock.elapsed(); }
    // Progress and log lines for the UI thread. They are collected and handed over in one go
    // (the latest stats per download, the log lines in order), so a busy or stalled UI thread
    // never faces an ever-growing queue of events from here.
    void queueStats(const TaskStats& st);
    void queueLog(qint64 id, const QString& line);

signals:
    void meta(qint64 id, const QString& fileName, const QString& filePath, qint64 total, bool resumable);
    void stats(const TaskStats& stats);
    void resumeData(qint64 id, const QByteArray& data);
    void finished(qint64 id, const QString& filePath);
    void failed(qint64 id, const QString& error, const QByteArray& resumeData);
    void stopped(qint64 id, const QByteArray& resumeData);
    void log(qint64 id, const QString& line);

protected:
    void run() override;

private:
    Q_INVOKABLE void deliver(); // UI thread
    void scheduleDeliveryLocked();
    QMutex m_outMx;
    QHash<qint64, TaskStats> m_outStats;
    QList<QPair<qint64, QString>> m_outLog;
    qint64 m_outDropped = 0;
    bool m_outPosted = false;

    void post(std::function<void()> fn);
    void unpauseSome();

    CURLM* m_multi = nullptr;
    QMutex m_mx;
    std::deque<std::function<void()>> m_cmds;
    std::atomic_bool m_quit{false};

    std::map<qint64, std::unique_ptr<HttpTask>> m_tasks;
    qint64 m_limit = 0;   // bytes/s, 0 = unlimited
    double m_bucket = 0;  // token bucket
    int m_maxConn = 8;
    qint64 m_exLimit = 0; // the exempt pool: same, for downloads ignoring traffic rules
    double m_exBucket = 0;
    int m_exMaxConn = 8;
    int m_perServer = 0;
    int connectionCap(bool exempt) const
    {
        const int c = exempt ? m_exMaxConn : m_maxConn;
        return m_perServer > 0 ? qMin(c, m_perServer) : c;
    }
    static void refill(double& bucket, qint64 limit, qint64 dtMs)
    {
        if (limit <= 0)
            return;
        bucket += double(limit) * double(dtMs) / 1000.0;
        bucket = qMin(bucket, qMax(double(limit) / 4.0, 16384.0)); // (windows.h min/max macros)
    }
    size_t m_rr = 0;
    QElapsedTimer m_clock;
    QHash<qint64, QByteArray> m_final;
};
