#pragma once
#include <curl/curl.h>

#include <QByteArray>
#include <QHash>
#include <QSet>
#include <QStringList>
#include <QString>
#include <memory>
#include <vector>

#include "core/Types.h"
#include "engines/www/FileWriter.h"

class CurlWorker;
class HttpTask;

// One byte range of the file served by (at most) one connection.
struct Segment {
    qint64 begin = 0;
    qint64 end = -1;   // inclusive; -1 = unknown (size not known yet)
    qint64 done = 0;   // bytes written starting at `begin`

    CURL* h = nullptr;
    int retries = 0;
    qint64 retryAt = 0; // worker clock ms; 0 = start as soon as a slot is free
    bool probe = false;
    bool validated = false;
    int source = 0;    // 0 = the original address, n = mirror n
    bool reachedEnd = false;
    bool paused = false;
    bool browserCheck = false; // the reply is a Cloudflare "are you a browser" challenge
    bool linkFailure = false;  // resuming: the link answered without the requested part
    bool webPage = false;      // ... and sent a web page instead
    int retryAfterSec = 0;     // the server's Retry-After (seconds), 0 = none
    QString usedUrl;           // the address this connection asked
    QString fatal;

    QByteArray contentDisposition, contentRange, etag, lastModified, contentType;
    char errbuf[CURL_ERROR_SIZE] = {};
    HttpTask* task = nullptr;

    qint64 cur() const { return begin + done; }
    qint64 remaining() const { return end < 0 ? -1 : end - cur() + 1; }
    bool complete() const { return end >= 0 && remaining() <= 0; }
};

// A single HTTP/HTTPS/FTP download split into dynamically-balanced segments.
// Lives entirely on the CurlWorker thread.
class HttpTask {
public:
    HttpTask(CurlWorker* worker, const TaskParams& params);
    ~HttpTask();

    qint64 id() const { return m_p.id; }
    void start();
    void stop();
    void tick(qint64 nowMs);
    void onDone(Segment* s, CURLcode rc, qint64 nowMs);
    TaskStats stats(double dtSec);
    QByteArray resumeData() const;
    bool isDead() const { return m_dead; }
    bool takeDirty() { const bool d = m_dirty; m_dirty = false; return d; }
    // Periodic save: resume data is taken first, the file is flushed on a helper thread, and only
    // then is the resume data reported, so saved progress never covers bytes that aren't on the
    // disk yet, and a slow disk doesn't stall the other downloads.
    void saveResumeDataDurably();
    void setMaxConnections(int n) { m_p.maxConnections = n < 1 ? 1 : n; }
    // In the pool of downloads ignoring traffic rules (the worker's exempt speed limit applies).
    bool exempt() const { return m_p.exempt; }
    void setExempt(bool on) { m_p.exempt = on; }
    // Per-download speed cap (token bucket refilled by the worker loop).
    void setSpeedLimit(qint64 bps) { m_limit = bps < 0 ? 0 : bps; m_bucket = 0; }
    bool taskThrottled() const { return m_limit > 0 && m_bucket <= 0; }
    bool hasSpeedLimit() const { return m_limit > 0; }
    void refillBucket(qint64 dtMs)
    {
        if (m_limit <= 0)
            return;
        m_bucket += double(m_limit) * double(dtMs) / 1000.0;
        const double cap = qMax(double(m_limit) / 4.0, 16384.0);
        if (m_bucket > cap)
            m_bucket = cap;
    }
    std::vector<std::unique_ptr<Segment>>& segments() { return m_segs; }
    // Joins neighbouring finished segments that no connection uses, so a long download with many
    // reconnects doesn't pile up segments (resume data, UI). Sorts the list by offset.
    void compactSegments();
    // Connections the server accepts for now (it turned more away with 503/429); 0 = no limit seen.
    int serverConnectionCap() const { return m_serverCap; }

    static size_t writeCb(char* ptr, size_t size, size_t nmemb, void* userdata);
    static size_t headerCb(char* ptr, size_t size, size_t nmemb, void* userdata);

private:
    bool restore(const QByteArray& data);
    bool isHttp() const;
    bool onFirstData(Segment* s);
    bool initMeta(Segment* s, long code);
    void adoptLink(Segment* s);
    void startSegment(Segment* s);
    void releaseHandle(Segment* s);
    int activeCount() const;
    bool allComplete() const;
    qint64 received() const;
    void resetAll();
    void complete();
    void fail(const QString& error);
    void log(const QString& line);
    // The same error over and over (a busy server, a flaky network): the first one is logged, the
    // rest within a minute only as a count.
    void logRepeated(const QString& line, qint64 nowMs);
    void reportRepeats(qint64 nowMs, bool all);
    static void mergeFinished(std::vector<std::unique_ptr<Segment>>& segs);

    CurlWorker* m_w;
    TaskParams m_p;
    std::vector<std::unique_ptr<Segment>> m_segs;
    FileWriter m_file;

    QString m_effUrl;
    QString m_fileName, m_finalPath, m_partPath;
    QByteArray m_etag, m_lastModified;
    qint64 m_total = -1;
    bool m_metaKnown = false;
    bool m_resumable = false;
    bool m_writeError = false;
    bool m_fatalTask = false;
    QStringList m_sources;      // original + mirrors
    QSet<int> m_badSources;     // mirrors that failed or serve something else
    int m_nextSource = 0;
    int pickSource();
    bool m_changedOnServer = false;
    // The saved (redirected) link stopped working, so the original address is being asked for a
    // fresh one. Cleared when the fresh link delivers; allows one refresh per expiry.
    bool m_linkRefreshed = false;
    // The user gave a new address: continue only if it serves a file of the same size.
    bool m_verifyAddress = false;
    QString currentUrl() const { return m_effUrl.isEmpty() ? m_p.url : m_effUrl; }
    bool m_dead = false;
    bool m_dirty = false;
    int m_restarts = 0;

    // A server that limits connections answers the extra ones with 503/429. Opening new ones (and
    // splitting the file further) for each refusal floods the server, the log and the UI, so the
    // download stays at what the server accepts and tries one more now and then.
    int m_serverCap = 0;
    bool m_probing = false;     // the cap was raised to see whether the server takes one more
    qint64 m_capProbeAt = 0;
    qint64 m_probeInterval = 0;
    int m_capLogged = 0;        // the cap last written to the log (it is logged once it settles)
    qint64 m_capChangedAt = 0;
    int m_capCode = 0;          // the status the server refused with

    struct Repeat {
        qint64 since = 0;   // when it was last logged in full; 0 = not within the window
        int suppressed = 0; // occurrences since then that were only counted
        QString latest;
    };
    QHash<QString, Repeat> m_repeats;
    void logRepeatSummary(const Repeat& r, qint64 nowMs);
    qint64 m_lastRepeatCheck = 0;

    qint64 m_tickBytes = 0;
    qint64 m_limit = 0;
    double m_bucket = 0;
    double m_speed = 0;
    bool m_speedInit = false;
};
