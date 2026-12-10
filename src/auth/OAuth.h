#pragma once

#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>
#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QTcpServer;
class QTimer;

// Tokens returned by an OAuth server.
struct TokenSet {
	QString access;
	QString refresh;
	QDateTime expiresAt; // invalid = never expires / unknown

	bool valid() const { return !access.isEmpty(); }
	bool expired() const { return expiresAt.isValid() && QDateTime::currentDateTimeUtc() >= expiresAt.addSecs(-60); }
	QString toJson() const;
	static TokenSet fromJson(const QString &json);
	static TokenSet fromReply(const QJsonObject &o, const QString &keepRefresh = {});
};

// Minimal JSON-over-HTTP helpers on one shared network manager.
namespace Net {
using JsonCallback = std::function<void(bool ok, int status, const QJsonObject &body, const QString &error)>;

QNetworkAccessManager *manager();
void getJson(const QUrl &url, const QList<QPair<QByteArray, QByteArray>> &headers, JsonCallback cb);
void postForm(const QUrl &url, const QUrlQuery &form, const QList<QPair<QByteArray, QByteArray>> &headers, JsonCallback cb);
void sendJson(const QByteArray &verb, const QUrl &url, const QJsonObject &body,
	      const QList<QPair<QByteArray, QByteArray>> &headers, JsonCallback cb);
// Best-effort human message from an API error body.
QString errorMessage(const QJsonObject &body, const QString &fallback);
} // namespace Net

// Authorization-code flow with PKCE and a loopback redirect
// (http://127.0.0.1:<random port>), as Google recommends for desktop apps.
// The user signs in on the platform's own page in their browser; the app
// never sees the password.
class LoopbackOAuth : public QObject {
	Q_OBJECT

public:
	struct Config {
		QString authUrl;
		QString tokenUrl;
		QString clientId;
		QString clientSecret; // optional
		QStringList scopes;
		QList<QPair<QString, QString>> extraAuthParams;
		// Platform differences (TikTok): the name of the client id field,
		// a fixed port and path for the redirect (0 = any free port),
		// how scopes are joined and a hex (not base64url) PKCE challenge.
		QString clientIdParam = QStringLiteral("client_id");
		quint16 port = 0;
		QString redirectPath;
		QString scopeSeparator = QStringLiteral(" ");
		bool hexChallenge = false;
	};

	explicit LoopbackOAuth(const Config &cfg, QObject *parent = nullptr);
	~LoopbackOAuth() override;

	void start();
	void cancel();

signals:
	void finished(const TokenSet &tokens);
	void failed(const QString &message);

private:
	void onConnection();
	void exchange(const QString &code);

	Config m_cfg;
	QTcpServer *m_server = nullptr;
	QTimer *m_timeout = nullptr;
	QString m_verifier;
	QString m_state;
	QString m_redirect;
	bool m_done = false;
};

// Poll helper for device-code flows (Twitch, Facebook): calls `poll` every
// `intervalSec` until it reports done or the code expires.
class DevicePoller : public QObject {
	Q_OBJECT

public:
	// poll(doneCallback): call doneCallback(true) when finished, (false) to keep polling.
	using PollFn = std::function<void(std::function<void(bool finished)>)>;

	DevicePoller(int intervalSec, int expiresInSec, PollFn poll, QObject *parent = nullptr);
	void start();
	void stop();
	bool active() const;
	// ask right now instead of waiting for the next tick ("I approved it, check")
	void pollNow();

signals:
	void expired();

private:
	void tick();

	QTimer *m_timer;
	QDateTime m_deadline;
	PollFn m_poll;
	bool m_busy = false;
};
