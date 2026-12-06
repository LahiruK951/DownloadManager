#include "engines/www/HttpTask.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>
#include <algorithm>

#include "core/DiskSpace.h"
#include "core/FileNamer.h"
#include "core/LinkCheck.h"
#include "engines/www/CurlWorker.h"

namespace {
constexpr qint64 kMinSplit = 512 * 1024; // never create a segment smaller than this
constexpr int kMaxRetries = 5;
constexpr qint64 kProbeFirstMs = 60 * 1000;     // a server that turned connections away: try one more after this
constexpr qint64 kProbeMaxMs = 10 * 60 * 1000;  // ... doubling (up to this) while it keeps refusing
constexpr qint64 kRepeatWindowMs = 60 * 1000;   // the same error within this is only counted

qint64 parseContentRangeTotal(const QByteArray& v)
{
    // "bytes 0-1023/4096"  or  "bytes */4096"
    const int slash = v.lastIndexOf('/');
    if (slash < 0)
        return -1;
    bool ok = false;
    const qint64 t = v.mid(slash + 1).trimmed().toLongLong(&ok);
    return ok ? t : -1;
}
} // namespace

HttpTask::HttpTask(CurlWorker* worker, const TaskParams& params)
    : m_w(worker), m_p(params)
{
    setMaxConnections(m_p.maxConnections);
    setSpeedLimit(m_p.speedLimit);
}

HttpTask::~HttpTask()
{
    for (auto& s : m_segs)
        releaseHandle(s.get());
    m_file.close();
}

void HttpTask::log(const QString& line) { m_w->queueLog(m_p.id, line); }

bool HttpTask::isHttp() const
{
    return m_p.url.startsWith(QLatin1String("http"), Qt::CaseInsensitive);
}

// ------------------------------------------------------------------ lifecycle

void HttpTask::start()
{
    if (!m_p.resumeData.isEmpty() && restore(m_p.resumeData)) {
        QString err;
        if (QFile::exists(m_partPath) && m_file.open(m_partPath, false, &err) && m_file.preallocate(m_total)) {
            m_metaKnown = true;
            m_resumable = true;
            log(QStringLiteral("Resuming at %1 of %2 bytes").arg(received()).arg(m_total));
            emit m_w->meta(m_p.id, m_fileName, m_finalPath, m_total, true);
            return; // tick() starts the unfinished segments
        }
        if (!DiskSpace::volumeAvailable(m_p.destDir)) {
            m_file.close();
            fail(DiskSpace::unavailableText(m_p.destDir)); // keeps the resume data; continues when it is back
            return;
        }
        log(QStringLiteral("Partial file is missing; starting over"));
        m_file.close();
        m_segs.clear();
    }
    resetAll();
}

void HttpTask::resetAll()
{
    for (auto& s : m_segs)
        releaseHandle(s.get());
    m_segs.clear();
    m_file.close();
    if (!m_partPath.isEmpty())
        QFile::remove(m_partPath);
    m_metaKnown = false;
    m_resumable = false;
    m_changedOnServer = false;
    m_total = -1;

    auto s = std::make_unique<Segment>();
    s->task = this;
    s->probe = true;
    m_segs.push_back(std::move(s));
    log(QStringLiteral("Connecting to %1").arg(m_p.url));
    startSegment(m_segs.back().get());
}

void HttpTask::stop()
{
    for (auto& s : m_segs)
        releaseHandle(s.get());
    m_file.close();
    m_dead = true;
}

void HttpTask::complete()
{
    for (auto& s : m_segs)
        releaseHandle(s.get());
    m_file.close();

    const QString target = FileNamer::completionTarget(m_finalPath, m_p.existingFile);
    if (!QFile::rename(m_partPath, target)) {
        fail(QStringLiteral("Cannot rename the downloaded file to %1").arg(target));
        return;
    }
    m_finalPath = target;
    reportRepeats(m_w->nowMs(), true);
    log(QStringLiteral("Download complete: %1").arg(QDir::toNativeSeparators(target)));
    m_dead = true;
    emit m_w->finished(m_p.id, target);
}

void HttpTask::fail(const QString& error)
{
    for (auto& s : m_segs)
        releaseHandle(s.get());
    m_file.close();
    reportRepeats(m_w->nowMs(), true);
    log(QStringLiteral("Error: %1").arg(error));
    m_dead = true;
    emit m_w->failed(m_p.id, error, resumeData());
}

// ------------------------------------------------------------------ segments

void HttpTask::startSegment(Segment* s)
{
    CURL* h = curl_easy_init();
    if (!h) { // out of memory or handles: try this connection again shortly
        s->h = nullptr;
        s->retryAt = m_w->nowMs() + 1000;
        logRepeated(QStringLiteral("Cannot open a connection now; trying again"), m_w->nowMs());
        return;
    }
    s->h = h;
    s->validated = false;
    s->reachedEnd = false;
    s->paused = false;
    s->fatal.clear();
    s->linkFailure = false;
    s->webPage = false;
    s->contentDisposition.clear();
    s->contentRange.clear();
    s->etag.clear();
    s->lastModified.clear();
    s->errbuf[0] = 0;
    s->retryAt = 0;
    s->retryAfterSec = 0;

    if (!m_resumable && m_metaKnown)
        s->done = 0; // cannot resume: restart this (only) segment from the beginning

    if (m_sources.isEmpty())
        m_sources = QStringList{m_p.url} + m_p.mirrors;
    s->usedUrl = s->source > 0 && s->source < m_sources.size() ? m_sources[s->source] : currentUrl();
    const QByteArray url = s->usedUrl.toUtf8();
    curl_easy_setopt(h, CURLOPT_URL, url.constData());
    curl_easy_setopt(h, CURLOPT_PRIVATE, s);
    curl_easy_setopt(h, CURLOPT_WRITEFUNCTION, &HttpTask::writeCb);
    curl_easy_setopt(h, CURLOPT_WRITEDATA, s);
    curl_easy_setopt(h, CURLOPT_HEADERFUNCTION, &HttpTask::headerCb);
    curl_easy_setopt(h, CURLOPT_HEADERDATA, s);
    curl_easy_setopt(h, CURLOPT_ERRORBUFFER, s->errbuf);
    curl_easy_setopt(h, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(h, CURLOPT_MAXREDIRS, 10L);
    curl_easy_setopt(h, CURLOPT_FAILONERROR, 1L);
    curl_easy_setopt(h, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(h, CURLOPT_CONNECTTIMEOUT, 30L);
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(h, CURLOPT_LOW_SPEED_TIME, 60L);
    curl_easy_setopt(h, CURLOPT_BUFFERSIZE, 131072L);
    curl_easy_setopt(h, CURLOPT_TCP_KEEPALIVE, 1L);
    if (m_p.ipVersion == 4 || m_p.ipVersion == 6)
        curl_easy_setopt(h, CURLOPT_IPRESOLVE, m_p.ipVersion == 4 ? long(CURL_IPRESOLVE_V4) : long(CURL_IPRESOLVE_V6));
    curl_easy_setopt(h, CURLOPT_SSL_OPTIONS, long(CURLSSLOPT_REVOKE_BEST_EFFORT));

    const QByteArray ua = headerSafe(m_p.userAgent).toUtf8();
    if (!ua.isEmpty())
        curl_easy_setopt(h, CURLOPT_USERAGENT, ua.constData());
    const QByteArray ref = headerSafe(m_p.referrer).toUtf8();
    if (!ref.isEmpty())
        curl_easy_setopt(h, CURLOPT_REFERER, ref.constData());
    const QByteArray cookies = headerSafe(m_p.cookies).toUtf8();
    if (!cookies.isEmpty())
        curl_easy_setopt(h, CURLOPT_COOKIE, cookies.constData());
    // Cookie engine on (no file): cookies a server sets while redirecting are sent on the next hop.
    curl_easy_setopt(h, CURLOPT_COOKIEFILE, "");
    // A form the browser submitted: the server only answers with the file to that POST.
    if (!m_p.postData.isEmpty()) {
        curl_easy_setopt(h, CURLOPT_POSTFIELDSIZE_LARGE, curl_off_t(m_p.postData.size()));
        curl_easy_setopt(h, CURLOPT_COPYPOSTFIELDS, m_p.postData.constData());
    }
    // The user chose to trust this server despite its certificate (self-signed NAS, router, ...).
    if (m_p.trustCertificate) {
        curl_easy_setopt(h, CURLOPT_SSL_VERIFYPEER, 0L);
        curl_easy_setopt(h, CURLOPT_SSL_VERIFYHOST, 0L);
    }
    // Server login. curl only sends it to this host (not after a redirect elsewhere) and
    // picks the method the server asks for: Basic, Digest, NTLM, Negotiate.
    const QByteArray user = m_p.user.toUtf8(), pass = m_p.password.toUtf8();
    if (!user.isEmpty()) {
        curl_easy_setopt(h, CURLOPT_USERNAME, user.constData());
        curl_easy_setopt(h, CURLOPT_PASSWORD, pass.constData());
        curl_easy_setopt(h, CURLOPT_HTTPAUTH, long(CURLAUTH_ANY));
    }
    const QByteArray proxy = m_p.proxy == QLatin1String("none") ? QByteArray() : m_p.proxy.toUtf8();
    if (m_p.proxy == QLatin1String("none"))
        curl_easy_setopt(h, CURLOPT_PROXY, ""); // direct, even if http_proxy is set in the environment
    else if (!proxy.isEmpty())
        curl_easy_setopt(h, CURLOPT_PROXY, proxy.constData());

    // The probe asks for "0-" so a 206 reply tells us ranges are supported
    // without spending an extra request.
    QByteArray range = QByteArray::number(s->cur()) + '-';
    if (m_metaKnown && m_resumable && s->end >= 0)
        range += QByteArray::number(s->end);
    curl_easy_setopt(h, CURLOPT_RANGE, range.constData());

    if (const CURLMcode mc = curl_multi_add_handle(m_w->multi(), h); mc != CURLM_OK) {
        curl_easy_cleanup(h);
        s->h = nullptr;
        s->retryAt = m_w->nowMs() + 1000;
        logRepeated(QStringLiteral("Cannot start a connection (%1); trying again").arg(QString::fromUtf8(curl_multi_strerror(mc))),
                    m_w->nowMs());
    }
}

void HttpTask::releaseHandle(Segment* s)
{
    if (!s->h)
        return;
    curl_multi_remove_handle(m_w->multi(), s->h);
    curl_easy_cleanup(s->h);
    s->h = nullptr;
    s->paused = false;
}

int HttpTask::activeCount() const
{
    return int(std::count_if(m_segs.begin(), m_segs.end(), [](const auto& s) { return s->h != nullptr; }));
}

qint64 HttpTask::received() const
{
    qint64 r = 0;
    for (const auto& s : m_segs)
        r += s->done;
    return r;
}

bool HttpTask::allComplete() const
{
    if (!m_metaKnown)
        return false;
    if (m_total == 0)
        return true;
    return std::all_of(m_segs.begin(), m_segs.end(), [](const auto& s) { return s->complete(); });
}

// ------------------------------------------------------------------ callbacks

size_t HttpTask::headerCb(char* ptr, size_t size, size_t nmemb, void* userdata)
{
    auto* s = static_cast<Segment*>(userdata);
    const size_t len = size * nmemb;
    const QByteArray line = QByteArray(ptr, qsizetype(len)).trimmed();
    if (line.startsWith("HTTP/")) { // new response (e.g. after a redirect)
        s->contentDisposition.clear();
        s->contentRange.clear();
        s->etag.clear();
        s->lastModified.clear();
        s->contentType.clear();
        s->browserCheck = false;
        s->retryAfterSec = 0;
        return len;
    }
    const int c = line.indexOf(':');
    if (c > 0) {
        const QByteArray key = line.left(c).trimmed().toLower();
        const QByteArray val = line.mid(c + 1).trimmed();
        if (key == "content-disposition")
            s->contentDisposition = val;
        else if (key == "content-range")
            s->contentRange = val;
        else if (key == "etag")
            s->etag = val;
        else if (key == "last-modified")
            s->lastModified = val;
        else if (key == "content-type")
            s->contentType = val;
        else if (key == "cf-mitigated" && val.toLower().contains("challenge"))
            s->browserCheck = true;
        else if (key == "retry-after") // seconds; the HTTP-date form is rare and ignored
            s->retryAfterSec = qBound(0, val.toInt(), 3600);
    }
    return len;
}

size_t HttpTask::writeCb(char* ptr, size_t size, size_t nmemb, void* userdata)
{
    auto* s = static_cast<Segment*>(userdata);
    HttpTask* t = s->task;
    const size_t n = size * nmemb;

    if (!s->validated) {
        if (!t->onFirstData(s))
            return 0; // abort; reason is in s->fatal
        s->validated = true;
    }
    if (t->m_w->throttled(t->exempt()) || t->taskThrottled()) {
        s->paused = true;
        return CURL_WRITEFUNC_PAUSE; // curl re-delivers this chunk after unpause
    }

    qint64 take = qint64(n);
    if (s->end >= 0) {
        const qint64 rem = s->remaining();
        if (rem <= 0) {
            s->reachedEnd = true;
            return 0;
        }
        take = qMin(take, rem);
    }
    if (!t->m_file.write(s->cur(), ptr, take)) {
        t->m_writeError = true;
        return 0;
    }
    s->done += take;
    t->m_tickBytes += take;
    t->m_dirty = true;
    t->m_w->consume(t->exempt(), take);
    if (t->m_limit > 0)
        t->m_bucket -= double(take);
    if (take < qint64(n)) { // range was shortened by a split: our part is done
        s->reachedEnd = true;
        return 0;
    }
    return n;
}

bool HttpTask::onFirstData(Segment* s)
{
    long code = 0;
    curl_easy_getinfo(s->h, CURLINFO_RESPONSE_CODE, &code);
    if (!m_metaKnown)
        return initMeta(s, code);
    if (!isHttp() || !m_resumable)
        return true;
    if (code != 206) {
        // An expired link often answers with a page (sign-in, "link expired") instead of the file.
        s->linkFailure = true;
        s->webPage = LinkCheck::isUnexpectedWebPage(s->contentType, s->contentDisposition, {m_fileName});
        s->fatal = s->webPage ? LinkCheck::webPageText(QUrl(m_p.url))
                              : QStringLiteral("Server ignored the range request (HTTP %1)").arg(code);
        return false;
    }
    const qint64 tot = parseContentRangeTotal(s->contentRange);
    if (tot > 0 && tot != m_total && s->source > 0) { // a mirror with a different file: drop the mirror only
        s->fatal = QStringLiteral("serves a file of a different size");
        return false;
    }
    if (tot > 0 && tot != m_total && (m_verifyAddress || m_linkRefreshed)) {
        // A new or refreshed link to something else: keep what was downloaded, let the user decide.
        s->fatal = QStringLiteral("The new link is a different file (%1 bytes instead of %2). The part already "
                                  "downloaded is kept; use Restart to download the new file from the beginning")
                       .arg(tot)
                       .arg(m_total);
        m_fatalTask = true;
        return false;
    }
    if (tot > 0 && tot != m_total) {
        s->fatal = QStringLiteral("File size changed on the server");
        m_changedOnServer = true;
        return false;
    }
    if (s->source == 0 && (m_effUrl.isEmpty() || m_linkRefreshed || m_verifyAddress))
        adoptLink(s);
    return true;
}

// The original or a new address delivered the right part: remember where it led, so the other
// connections and the next resume use that link directly.
void HttpTask::adoptLink(Segment* s)
{
    char* eff = nullptr;
    curl_easy_getinfo(s->h, CURLINFO_EFFECTIVE_URL, &eff);
    if (eff && *eff)
        m_effUrl = QString::fromUtf8(eff);
    if (!s->etag.isEmpty() && !m_etag.isEmpty() && s->etag != m_etag)
        log(QStringLiteral("The server reports another version tag, but the size is the same; continuing"));
    if (!s->etag.isEmpty())
        m_etag = s->etag;
    if (m_verifyAddress)
        log(QStringLiteral("The new link is the same file; continuing at %1 of %2 bytes").arg(received()).arg(m_total));
    else if (m_linkRefreshed)
        log(QStringLiteral("Got a fresh link; continuing"));
    m_verifyAddress = false;
    m_linkRefreshed = false;
    m_dirty = true;
}

bool HttpTask::initMeta(Segment* s, long code)
{
    curl_off_t cl = -1;
    curl_easy_getinfo(s->h, CURLINFO_CONTENT_LENGTH_DOWNLOAD_T, &cl);
    char* eff = nullptr;
    curl_easy_getinfo(s->h, CURLINFO_EFFECTIVE_URL, &eff);
    if (eff)
        m_effUrl = QString::fromUtf8(eff);

    if (isHttp()) {
        if (code == 206) {
            m_total = parseContentRangeTotal(s->contentRange);
            m_resumable = m_total > 0;
        } else {
            m_total = cl >= 0 ? qint64(cl) : -1;
            m_resumable = false;
        }
    } else { // FTP: SIZE + REST
        m_total = cl > 0 ? qint64(cl) : -1;
        m_resumable = m_total > 0;
    }
    m_etag = s->etag;
    m_lastModified = s->lastModified;

    // A web page where a file was expected: an expired file-host link, a sign-in wall or a
    // countdown/captcha page. Saving it as "file.zip" would only produce a broken file.
    if (isHttp()
        && LinkCheck::isUnexpectedWebPage(s->contentType, s->contentDisposition,
                                          {m_p.fileName, FileNamer::fromUrl(QUrl(m_p.url)), FileNamer::fromUrl(QUrl(m_effUrl))})) {
        s->fatal = LinkCheck::webPageText(QUrl(m_p.url));
        m_fatalTask = true;
        return false;
    }

    QString name = m_p.fileName;
    if (name.isEmpty())
        name = FileNamer::fromContentDisposition(s->contentDisposition);
    if (name.isEmpty())
        name = FileNamer::fromUrl(QUrl(m_effUrl));
    if (name.isEmpty())
        name = FileNamer::fromUrl(QUrl(m_p.url));
    name = FileNamer::sanitize(name);

    if (!QDir().mkpath(m_p.destDir)) {
        s->fatal = QStringLiteral("Cannot create folder %1").arg(QDir::toNativeSeparators(m_p.destDir));
        m_fatalTask = true;
        return false;
    }
    bool exists = false;
    m_finalPath = FileNamer::resolveTarget(m_p.destDir, name, m_p.existingFile, &exists);
    if (exists) { // "ask": stop before touching anything; the user decides
        s->fatal = QStringLiteral("File already exists: %1").arg(name);
        m_fatalTask = true;
        return false;
    }
    m_fileName = QFileInfo(m_finalPath).fileName();
    m_partPath = m_finalPath + FileNamer::kPartSuffix;

    if (m_total > 0) { // the part file is sparse, so nothing reserves the space: check first
        const qint64 free = DiskSpace::freeBytes(m_p.destDir);
        if (free >= 0 && free < m_total + DiskSpace::kMargin) {
            s->fatal = DiskSpace::shortageText(m_total, free, m_p.destDir);
            m_fatalTask = true;
            return false;
        }
    }
    QString err;
    if (!m_file.open(m_partPath, true, &err)) {
        s->fatal = QStringLiteral("Cannot create file: %1").arg(err);
        m_fatalTask = true;
        return false;
    }
    if (m_total > 0 && !m_file.preallocate(m_total)) {
        s->fatal = QStringLiteral("Cannot allocate %1 bytes: %2").arg(m_total).arg(m_file.lastError());
        m_fatalTask = true;
        return false;
    }
    s->end = m_total > 0 ? m_total - 1 : -1;
    s->probe = false;
    m_metaKnown = true;
    m_dirty = true;

    log(QStringLiteral("HTTP %1, size %2, %3")
            .arg(code)
            .arg(m_total >= 0 ? QString::number(m_total) : QStringLiteral("unknown"))
            .arg(m_resumable ? QStringLiteral("resume supported") : QStringLiteral("resume NOT supported")));
    if (m_effUrl != m_p.url)
        log(QStringLiteral("Redirected to %1").arg(m_effUrl));
    emit m_w->meta(m_p.id, m_fileName, m_finalPath, m_total, m_resumable);
    return true;
}

// ------------------------------------------------------------------ scheduling

void HttpTask::onDone(Segment* s, CURLcode rc, qint64 nowMs)
{
    long code = 0;
    curl_easy_getinfo(s->h, CURLINFO_RESPONSE_CODE, &code);
    const QString curlErr = s->errbuf[0] ? QString::fromUtf8(s->errbuf).trimmed()
                                         : QString::fromUtf8(curl_easy_strerror(rc));
    // Empty body: the write callback never ran, so collect metadata now.
    if (rc == CURLE_OK && !m_metaKnown && !initMeta(s, code)) {
        releaseHandle(s);
        fail(s->fatal);
        return;
    }
    releaseHandle(s);
    if (m_dead)
        return;

    if (m_writeError) {
        fail(QStringLiteral("Disk write error: %1").arg(m_file.lastError()));
        return;
    }
    if (m_fatalTask) {
        fail(s->fatal);
        return;
    }

    bool ok = s->reachedEnd || rc == CURLE_OK;
    if (ok) {
        if (s->end < 0) { // size was unknown: the transfer ending cleanly means done
            m_total = s->done;
            s->end = s->done - 1;
        } else if (!s->complete()) {
            ok = false; // connection closed before our range was delivered
        }
    }
    if (ok) {
        s->retries = 0;
        if (allComplete())
            complete();
        return;
    }

    // A mirror let us down: forget it for this download and fetch this part from the original.
    if (s->source > 0) {
        m_badSources.insert(s->source);
        log(QStringLiteral("Mirror %1 failed (%2); using the original address for this part")
                .arg(m_sources.value(s->source), !s->fatal.isEmpty() ? s->fatal : (code >= 400 ? QStringLiteral("HTTP %1").arg(code) : curlErr)));
        s->source = 0;
        s->fatal.clear();
        s->validated = false;
        s->retryAt = nowMs;
        return;
    }
    // Resuming with a link that no longer works. Download sites often redirect to a signed link
    // that expires after a few hours; the original address hands out a fresh one.
    const bool linkCode = code == 401 || code == 403 || code == 404 || code == 410 || code == 416;
    if (isHttp() && m_metaKnown && (linkCode || s->linkFailure) && !s->browserCheck) {
        auto retryNow = [s, nowMs] {
            s->fatal.clear();
            s->retryAt = nowMs; // not counted as a retry
        };
        if (s->usedUrl != currentUrl()) { // asked before another connection replaced the link
            retryNow();
            return;
        }
        if (!m_effUrl.isEmpty() && m_effUrl != m_p.url && !m_linkRefreshed) {
            log(QStringLiteral("The saved link no longer works (%1); asking %2 for a fresh one")
                    .arg(code >= 400 ? QStringLiteral("HTTP %1").arg(code) : s->fatal, m_p.url));
            m_effUrl.clear();
            m_linkRefreshed = true;
            retryNow();
            return;
        }
        if (s->webPage) { // the original address sends a page too: nothing left to try here
            fail(s->fatal);
            return;
        }
    }
    if (m_changedOnServer) {
        if (++m_restarts > 2) {
            fail(QStringLiteral("The file keeps changing on the server"));
            return;
        }
        log(QStringLiteral("File changed on the server; restarting from scratch"));
        resetAll();
        return;
    }

    if (rc == CURLE_PEER_FAILED_VERIFICATION || rc == CURLE_SSL_CACERT_BADFILE) {
        fail(QStringLiteral("Untrusted certificate: %1").arg(curlErr));
        return;
    }
    if (rc == CURLE_LOGIN_DENIED || (code == 401 && !m_p.user.isEmpty())) {
        fail(m_p.user.isEmpty() ? QStringLiteral("Login required: the server asks for a user name and password")
                                : QStringLiteral("Login failed: the server did not accept the user name or password"));
        return;
    }
    // Only a real browser gets past this check; retrying from here cannot help.
    if (s->browserCheck && code >= 400) {
        fail(LinkCheck::browserCheckText(code));
        return;
    }
    const QString err = !s->fatal.isEmpty() ? s->fatal
                        : code >= 400       ? LinkCheck::httpErrorText(code, QUrl(m_p.url))
                                            : curlErr;
    // Permanent client errors: don't hammer the server.
    if (code >= 400 && code < 500 && code != 408 && code != 429) {
        fail(err);
        return;
    }

    // The server is busy, or limits connections, while other connections still work: stay at what
    // it accepts (this part waits for a free slot) instead of retrying, and splitting, ever more.
    const bool busy = code == 503 || code == 429;
    if (busy && m_metaKnown && m_resumable && activeCount() > 0) {
        const int cap = activeCount();
        if (m_probing) // it took one more and then turned it away: wait longer before the next try
            m_probeInterval = qMin(m_probeInterval * 2, kProbeMaxMs);
        m_probing = false;
        if (m_probeInterval <= 0)
            m_probeInterval = kProbeFirstMs;
        m_capProbeAt = nowMs + qMax<qint64>(m_probeInterval, s->retryAfterSec * 1000LL);
        if (m_serverCap == 0 || cap < m_serverCap) {
            m_serverCap = cap;
            m_capChangedAt = nowMs;
            m_capCode = int(code);
        }
        s->retries = 0;
        s->retryAt = nowMs + s->retryAfterSec * 1000LL;
        return;
    }

    const int idx = int(std::find_if(m_segs.begin(), m_segs.end(), [s](const auto& p) { return p.get() == s; }) - m_segs.begin());
    if (++s->retries <= kMaxRetries) {
        const qint64 delay = qMax(1000LL << (s->retries - 1), s->retryAfterSec * 1000LL);
        s->retryAt = nowMs + delay;
        logRepeated(QStringLiteral("Connection %1: %2 (retry %3/%4 in %5 s)").arg(idx + 1).arg(err).arg(s->retries).arg(kMaxRetries).arg(delay / 1000),
                    nowMs);
        return;
    }
    if (activeCount() > 0) { // other connections still work: keep trying slowly
        s->retries = 0;
        s->retryAt = nowMs + qMax(30000LL, s->retryAfterSec * 1000LL);
        logRepeated(QStringLiteral("Connection %1: %2 (will retry in %3 s)").arg(idx + 1).arg(err).arg((s->retryAt - nowMs) / 1000), nowMs);
        return;
    }
    fail(err);
}

void HttpTask::tick(qint64 nowMs)
{
    if (m_dead)
        return;
    if (nowMs - m_lastRepeatCheck >= 5000) {
        m_lastRepeatCheck = nowMs;
        reportRepeats(nowMs, false);
    }
    int active = activeCount();
    int maxConn = m_resumable ? m_p.maxConnections : 1;
    if (m_serverCap > 0) {
        if (nowMs >= m_capProbeAt) { // quiet for a while: see whether the server takes one more
            ++m_serverCap;
            m_probing = true;
            m_capProbeAt = nowMs + m_probeInterval;
            m_capChangedAt = nowMs;
            if (m_serverCap >= m_p.maxConnections) {
                m_serverCap = 0;
                m_probing = false;
                m_probeInterval = 0;
                if (m_capLogged > 0)
                    log(QStringLiteral("The server accepts all connections again"));
                m_capLogged = 0;
            }
        }
        // Logged once it settles (while connections are refused one by one it drops quickly).
        if (m_serverCap > 0 && m_serverCap != m_capLogged && nowMs - m_capChangedAt >= 2000) {
            log(QStringLiteral("The server turns away extra connections (HTTP %1); using %2").arg(m_capCode).arg(m_serverCap));
            m_capLogged = m_serverCap;
        }
        if (m_serverCap > 0)
            maxConn = qMin(maxConn, m_serverCap);
    }

    // 1) (re)start idle unfinished segments: resumed ones and retries whose time has come
    for (auto& up : m_segs) {
        Segment* s = up.get();
        if (active >= maxConn)
            break;
        if (s->h || s->complete() || nowMs < s->retryAt)
            continue;
        if (!m_metaKnown && !s->probe)
            continue;
        startSegment(s);
        ++active;
    }

    // 2) dynamic segmentation: split the largest remaining range in half -- but only when no part is
    //    waiting for a connection (a retry whose time hasn't come): that part gets the next free slot.
    //    Otherwise each failed connection would add a segment, and they pile up by the thousand.
    if (!m_metaKnown || !m_resumable)
        return;
    if (std::any_of(m_segs.begin(), m_segs.end(), [](const auto& s) { return !s->h && !s->complete(); }))
        return;
    while (active < maxConn) {
        Segment* best = nullptr;
        for (auto& up : m_segs) {
            Segment* s = up.get();
            if (s->h && (!best || s->remaining() > best->remaining()))
                best = s;
        }
        if (!best || best->remaining() < 2 * kMinSplit)
            break;
        const qint64 upper = best->remaining() / 2;
        auto ns = std::make_unique<Segment>();
        ns->task = this;
        ns->begin = best->cur() + (best->remaining() - upper);
        ns->end = best->end;
        best->end = ns->begin - 1;
        ns->source = pickSource(); // spread the connections over the mirrors
        Segment* raw = ns.get();
        m_segs.push_back(std::move(ns));
        startSegment(raw);
        ++active;
        m_dirty = true;
    }
}

// ------------------------------------------------------------------ state

TaskStats HttpTask::stats(double dtSec)
{
    TaskStats st;
    st.id = m_p.id;
    st.total = m_total;
    st.received = received();
    const double inst = dtSec > 0 ? double(m_tickBytes) / dtSec : 0;
    m_speed = m_speedInit ? 0.6 * m_speed + 0.4 * inst : inst;
    m_speedInit = true;
    m_tickBytes = 0;
    st.speed = m_speed;
    st.connections = activeCount();
    st.segments.reserve(qsizetype(m_segs.size() * 3));
    for (const auto& s : m_segs)
        st.segments << s->begin << s->end << s->done;
    return st;
}

void HttpTask::saveResumeDataDurably()
{
    compactSegments();
    const QByteArray rd = resumeData();
    CurlWorker* w = m_w;
    const qint64 id = m_p.id;
    if (!m_file.flushAsync([w, id, rd](bool ok) {
            if (ok)
                emit w->resumeData(id, rd); // from the helper thread: queued to the manager
        }))
        m_dirty = true; // the disk is still busy with the last flush: try again next round
}

QByteArray HttpTask::resumeData() const
{
    if (!m_metaKnown || !m_resumable)
        return {};
    QJsonObject o;
    o[QStringLiteral("v")] = 1;
    o[QStringLiteral("resumable")] = true;
    o[QStringLiteral("total")] = m_total;
    o[QStringLiteral("url")] = m_effUrl;
    o[QStringLiteral("fileName")] = m_fileName;
    o[QStringLiteral("finalPath")] = m_finalPath;
    o[QStringLiteral("partPath")] = m_partPath;
    o[QStringLiteral("etag")] = QString::fromLatin1(m_etag);
    o[QStringLiteral("lastModified")] = QString::fromLatin1(m_lastModified);
    if (m_verifyAddress) // a changed address not yet confirmed to be the same file
        o[QStringLiteral("verifyAddress")] = true;
    QJsonArray segs;
    for (const auto& s : m_segs)
        segs.append(QJsonArray{s->begin, s->end, s->done});
    o[QStringLiteral("segments")] = segs;
    return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

bool HttpTask::restore(const QByteArray& data)
{
    const QJsonObject o = QJsonDocument::fromJson(data).object();
    if (o.value(QStringLiteral("v")).toInt() != 1 || !o.value(QStringLiteral("resumable")).toBool())
        return false;
    m_total = o.value(QStringLiteral("total")).toInteger(-1);
    m_effUrl = o.value(QStringLiteral("url")).toString();
    m_fileName = o.value(QStringLiteral("fileName")).toString();
    m_finalPath = o.value(QStringLiteral("finalPath")).toString();
    m_partPath = o.value(QStringLiteral("partPath")).toString();
    m_etag = o.value(QStringLiteral("etag")).toString().toLatin1();
    m_lastModified = o.value(QStringLiteral("lastModified")).toString().toLatin1();
    m_verifyAddress = o.value(QStringLiteral("verifyAddress")).toBool();

    std::vector<std::unique_ptr<Segment>> segs;
    for (const auto& v : o.value(QStringLiteral("segments")).toArray()) {
        const QJsonArray a = v.toArray();
        if (a.size() != 3)
            return false;
        auto s = std::make_unique<Segment>();
        s->task = this;
        s->begin = a[0].toInteger();
        s->end = a[1].toInteger();
        s->done = a[2].toInteger();
        if (s->end < s->begin - 1 || s->done < 0 || s->done > s->end - s->begin + 1)
            return false;
        segs.push_back(std::move(s));
    }
    if (m_total <= 0 || segs.empty() || m_partPath.isEmpty())
        return false;

    // Merge adjacent completed segments so the list doesn't grow forever.
    mergeFinished(segs);
    m_segs = std::move(segs);
    return true;
}

void HttpTask::mergeFinished(std::vector<std::unique_ptr<Segment>>& segs)
{
    // Moving the unique_ptrs keeps every Segment where it is: curl handles point at them.
    std::stable_sort(segs.begin(), segs.end(), [](const auto& a, const auto& b) { return a->begin < b->begin; });
    std::vector<std::unique_ptr<Segment>> out;
    out.reserve(segs.size());
    for (auto& s : segs) {
        Segment* last = out.empty() ? nullptr : out.back().get();
        if (last && !last->h && !s->h && last->complete() && s->complete() && last->end + 1 == s->begin) {
            last->end = s->end;
            last->done = last->end - last->begin + 1;
        } else {
            out.push_back(std::move(s));
        }
    }
    segs = std::move(out);
}

void HttpTask::compactSegments()
{
    if (m_segs.size() > 1)
        mergeFinished(m_segs);
}

// ------------------------------------------------------------------ repeated errors

void HttpTask::logRepeated(const QString& line, qint64 nowMs)
{
    static const QRegularExpression digits(QStringLiteral("\\d+"));
    QString key = line;
    key.replace(digits, QStringLiteral("#")); // "Connection 7 ... retry 2/5" is the same error as "Connection 9 ... retry 4/5"
    Repeat& r = m_repeats[key];
    if (r.since > 0 && nowMs - r.since < kRepeatWindowMs) {
        ++r.suppressed;
        r.latest = line;
        return;
    }
    if (r.suppressed > 0) // the window passed before the periodic report got to it
        logRepeatSummary(r, nowMs);
    r.since = nowMs;
    r.suppressed = 0;
    log(line);
}

void HttpTask::reportRepeats(qint64 nowMs, bool all)
{
    for (auto it = m_repeats.begin(); it != m_repeats.end();) {
        Repeat& r = it.value();
        if (!all && nowMs - r.since < kRepeatWindowMs) {
            ++it;
            continue;
        }
        if (r.suppressed > 0)
            logRepeatSummary(r, nowMs);
        it = m_repeats.erase(it); // the next one is logged in full again
    }
}

void HttpTask::logRepeatSummary(const Repeat& r, qint64 nowMs)
{
    log(QStringLiteral("The same error happened %1 more times in the last %2 s; latest: %3")
            .arg(r.suppressed)
            .arg((nowMs - r.since + 500) / 1000)
            .arg(r.latest));
}

// Round-robin over the original address and the mirrors that still work.
int HttpTask::pickSource()
{
    if (m_sources.size() <= 1)
        return 0;
    for (int i = 0; i < m_sources.size(); ++i) {
        m_nextSource = (m_nextSource + 1) % int(m_sources.size());
        if (m_nextSource == 0 || !m_badSources.contains(m_nextSource))
            return m_nextSource;
    }
    return 0;
}
