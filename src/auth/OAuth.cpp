#include "OAuth.h"

#include <QPointer>

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QHostAddress>
#include <QJsonArray>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

// ---------------------------------------------------------------- TokenSet

QString TokenSet::toJson() const
{
	QJsonObject o;
	o["access"] = access;
	o["refresh"] = refresh;
	if (expiresAt.isValid())
		o["expires_at"] = expiresAt.toString(Qt::ISODate);
	return QString::fromUtf8(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

TokenSet TokenSet::fromJson(const QString &json)
{
	TokenSet t;
	const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
	t.access = o["access"].toString();
	t.refresh = o["refresh"].toString();
	if (o.contains("expires_at"))
		t.expiresAt = QDateTime::fromString(o["expires_at"].toString(), Qt::ISODate);
	return t;
}

TokenSet TokenSet::fromReply(const QJsonObject &o, const QString &keepRefresh)
{
	TokenSet t;
	t.access = o["access_token"].toString();
	t.refresh = o["refresh_token"].toString();
	if (t.refresh.isEmpty())
		t.refresh = keepRefresh; // Google omits it on refresh
	const qint64 expiresIn = o["expires_in"].toVariant().toLongLong();
	if (expiresIn > 0)
		t.expiresAt = QDateTime::currentDateTimeUtc().addSecs(expiresIn);
	return t;
}

// ---------------------------------------------------------------- Net

QNetworkAccessManager *Net::manager()
{
	static QNetworkAccessManager *m = new QNetworkAccessManager();
	return m;
}

static void handleReply(QNetworkReply *reply, Net::JsonCallback cb)
{
	QObject::connect(reply, &QNetworkReply::finished, reply, [reply, cb]() {
		const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
		const QByteArray data = reply->readAll();
		QJsonObject body;
		const QJsonDocument doc = QJsonDocument::fromJson(data);
		if (doc.isObject())
			body = doc.object();
		else if (doc.isArray())
			body["items"] = doc.array();
		const bool ok = reply->error() == QNetworkReply::NoError && status >= 200 && status < 300;
		QString err;
		if (!ok)
			err = Net::errorMessage(body, reply->errorString());
		reply->deleteLater();
		cb(ok, status, body, err);
	});
}

static QNetworkRequest makeRequest(const QUrl &url, const QList<QPair<QByteArray, QByteArray>> &headers)
{
	QNetworkRequest req(url);
	req.setHeader(QNetworkRequest::UserAgentHeader, QByteArray("live.studio/" LS_VERSION));
	// without this a stalled connection never finishes, and whatever waits on it (a sign-in poll) waits forever
	req.setTransferTimeout(30000);
	for (const auto &h : headers)
		req.setRawHeader(h.first, h.second);
	return req;
}

void Net::getJson(const QUrl &url, const QList<QPair<QByteArray, QByteArray>> &headers, JsonCallback cb)
{
	handleReply(manager()->get(makeRequest(url, headers)), std::move(cb));
}

void Net::postForm(const QUrl &url, const QUrlQuery &form, const QList<QPair<QByteArray, QByteArray>> &headers,
		   JsonCallback cb)
{
	QNetworkRequest req = makeRequest(url, headers);
	req.setHeader(QNetworkRequest::ContentTypeHeader, "application/x-www-form-urlencoded");
	handleReply(manager()->post(req, form.toString(QUrl::FullyEncoded).toUtf8()), std::move(cb));
}

void Net::sendJson(const QByteArray &verb, const QUrl &url, const QJsonObject &body,
		   const QList<QPair<QByteArray, QByteArray>> &headers, JsonCallback cb)
{
	QNetworkRequest req = makeRequest(url, headers);
	req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
	const QByteArray payload = QJsonDocument(body).toJson(QJsonDocument::Compact);
	handleReply(manager()->sendCustomRequest(req, verb, payload), std::move(cb));
}

QString Net::errorMessage(const QJsonObject &body, const QString &fallback)
{
	// Google: {"error":{"message":...}} or {"error":"x","error_description":...}
	// Twitch: {"message":...}  Facebook: {"error":{"message":...}}
	if (body["error"].isObject()) {
		const QString m = body["error"].toObject()["message"].toString();
		if (!m.isEmpty())
			return m;
	}
	if (body.contains("error_description"))
		return body["error_description"].toString();
	if (body.contains("message"))
		return body["message"].toString();
	if (body["error"].isString())
		return body["error"].toString();
	return fallback;
}

// ---------------------------------------------------------------- LoopbackOAuth

static QString base64Url(const QByteArray &data)
{
	return QString::fromLatin1(data.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

static QByteArray randomBytes(int n)
{
	QByteArray b(n, Qt::Uninitialized);
	for (int i = 0; i < n; i++)
		b[i] = char(QRandomGenerator::system()->bounded(256));
	return b;
}

LoopbackOAuth::LoopbackOAuth(const Config &cfg, QObject *parent) : QObject(parent), m_cfg(cfg) {}

LoopbackOAuth::~LoopbackOAuth()
{
	cancel();
}

void LoopbackOAuth::start()
{
	m_server = new QTcpServer(this);
	if (!m_server->listen(QHostAddress::LocalHost, m_cfg.port)) {
		emit failed(m_cfg.port ? QStringLiteral("المنفذ %1 مشغول، سكّر أي نافذة تسجيل دخول تانية وجرّب مرة تانية.").arg(m_cfg.port)
				       : QStringLiteral("تعذّر فتح منفذ محلي لتسجيل الدخول."));
		return;
	}
	connect(m_server, &QTcpServer::newConnection, this, &LoopbackOAuth::onConnection);

	m_verifier = base64Url(randomBytes(48));
	m_state = base64Url(randomBytes(16));
	m_redirect = QStringLiteral("http://127.0.0.1:%1%2").arg(m_server->serverPort()).arg(m_cfg.redirectPath);
	const QByteArray digest = QCryptographicHash::hash(m_verifier.toLatin1(), QCryptographicHash::Sha256);
	const QString challenge = m_cfg.hexChallenge ? QString::fromLatin1(digest.toHex()) : base64Url(digest);

	QUrl url(m_cfg.authUrl);
	QUrlQuery q;
	q.addQueryItem(m_cfg.clientIdParam, m_cfg.clientId);
	q.addQueryItem("redirect_uri", m_redirect);
	q.addQueryItem("response_type", "code");
	q.addQueryItem("scope", m_cfg.scopes.join(m_cfg.scopeSeparator));
	q.addQueryItem("state", m_state);
	q.addQueryItem("code_challenge", challenge);
	q.addQueryItem("code_challenge_method", "S256");
	for (const auto &p : m_cfg.extraAuthParams)
		q.addQueryItem(p.first, p.second);
	url.setQuery(q);

	// Give up after 5 minutes if the browser never comes back.
	m_timeout = new QTimer(this);
	m_timeout->setSingleShot(true);
	connect(m_timeout, &QTimer::timeout, this, [this]() {
		if (!m_done) {
			m_done = true;
			emit failed(QStringLiteral("انتهى وقت تسجيل الدخول. حاول مرة تانية."));
		}
		cancel();
	});
	m_timeout->start(5 * 60 * 1000);

	QDesktopServices::openUrl(url);
}

void LoopbackOAuth::cancel()
{
	if (m_server) {
		m_server->close();
		m_server->deleteLater();
		m_server = nullptr;
	}
}

static void respond(QTcpSocket *sock, bool ok)
{
	const QString title = ok ? QStringLiteral("تم تسجيل الدخول") : QStringLiteral("ما زبط تسجيل الدخول");
	const QString text = ok ? QStringLiteral("ارجع لبرنامج Livey Studio، فيك تسكّر هالصفحة.")
				: QStringLiteral("ارجع لبرنامج Livey Studio وجرّب مرة تانية.");
	const QByteArray html = QStringLiteral(
		"<!doctype html><html lang=\"ar\" dir=\"rtl\"><meta charset=\"utf-8\"><title>Livey Studio</title>"
		"<body style=\"background:#0d0b07;color:#f3ead3;font-family:sans-serif;display:flex;align-items:center;"
		"justify-content:center;height:100vh;margin:0\"><div style=\"text-align:center\">"
		"<h1 style=\"color:#f6c24a\">%1</h1><p>%2</p></div></body></html>")
					.arg(title, text)
					.toUtf8();
	QByteArray resp = "HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\nConnection: close\r\nContent-Length: " +
			  QByteArray::number(html.size()) + "\r\n\r\n" + html;
	sock->write(resp);
	sock->flush();
	sock->disconnectFromHost();
}

void LoopbackOAuth::onConnection()
{
	while (m_server && m_server->hasPendingConnections()) {
		QTcpSocket *sock = m_server->nextPendingConnection();
		connect(sock, &QTcpSocket::disconnected, sock, &QObject::deleteLater);
		connect(sock, &QTcpSocket::readyRead, this, [this, sock]() {
			const QByteArray line = sock->readLine();
			// "GET /?code=...&state=... HTTP/1.1"
			const QList<QByteArray> parts = line.split(' ');
			if (parts.size() < 2 || parts[0] != "GET") {
				sock->disconnectFromHost();
				return;
			}
			const QUrl url(QStringLiteral("http://127.0.0.1") + QString::fromLatin1(parts[1]));
			const QUrlQuery q(url);
			if (!q.hasQueryItem("code") && !q.hasQueryItem("error")) {
				sock->disconnectFromHost(); // favicon and the like
				return;
			}
			if (m_done) {
				respond(sock, true);
				return;
			}
			if (q.queryItemValue("state") != m_state || q.hasQueryItem("error")) {
				respond(sock, false);
				m_done = true;
				emit failed(q.hasQueryItem("error") ? QStringLiteral("تم إلغاء تسجيل الدخول.")
								    : QStringLiteral("رد غير صالح من صفحة تسجيل الدخول."));
				return;
			}
			respond(sock, true);
			m_done = true;
			exchange(q.queryItemValue("code", QUrl::FullyDecoded));
		});
	}
}

void LoopbackOAuth::exchange(const QString &code)
{
	QUrlQuery form;
	form.addQueryItem("grant_type", "authorization_code");
	form.addQueryItem("code", code);
	form.addQueryItem(m_cfg.clientIdParam, m_cfg.clientId);
	if (!m_cfg.clientSecret.isEmpty())
		form.addQueryItem("client_secret", m_cfg.clientSecret);
	form.addQueryItem("redirect_uri", m_redirect);
	form.addQueryItem("code_verifier", m_verifier);
	Net::postForm(QUrl(m_cfg.tokenUrl), form, {}, [this](bool ok, int, const QJsonObject &body, const QString &err) {
		cancel();
		if (!ok) {
			emit failed(err);
			return;
		}
		const TokenSet t = TokenSet::fromReply(body);
		if (!t.valid())
			emit failed(Net::errorMessage(body, QStringLiteral("ما وصل رمز الدخول.")));
		else
			emit finished(t);
	});
}

// ---------------------------------------------------------------- DevicePoller

DevicePoller::DevicePoller(int intervalSec, int expiresInSec, PollFn poll, QObject *parent)
	: QObject(parent),
	  m_timer(new QTimer(this)),
	  m_deadline(QDateTime::currentDateTimeUtc().addSecs(expiresInSec > 0 ? expiresInSec : 600)),
	  m_poll(std::move(poll))
{
	m_timer->setInterval(std::max(intervalSec, 2) * 1000);
	connect(m_timer, &QTimer::timeout, this, &DevicePoller::tick);
}

void DevicePoller::start()
{
	m_timer->start();
}

void DevicePoller::stop()
{
	m_timer->stop();
}

bool DevicePoller::active() const
{
	return m_timer->isActive();
}

void DevicePoller::pollNow()
{
	if (m_timer->isActive())
		tick();
}

void DevicePoller::tick()
{
	if (QDateTime::currentDateTimeUtc() > m_deadline) {
		stop();
		emit expired();
		return;
	}
	if (m_busy)
		return;
	m_busy = true;
	// the poller can be deleted (a new sign-in started) while a request is out
	QPointer<DevicePoller> self(this);
	m_poll([self](bool finished) {
		if (!self)
			return;
		DevicePoller *const me = self.data();
		me->m_busy = false;
		if (finished)
			me->stop();
	});
}
