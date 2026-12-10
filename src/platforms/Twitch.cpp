#include "Twitch.h"

#include "app/BuildConfig.h"

#include <QDesktopServices>
#include <QJsonArray>
#include <QRandomGenerator>
#include <QSslSocket>
#include <QTimer>

// chat: send as the streamer, delete comments, ban / time out
static const char *kScopes = "channel:read:stream_key channel:manage:broadcast user:write:chat "
			     "moderator:manage:banned_users moderator:manage:chat_messages";
static QString helix()
{
	static const QString base = Platform::apiBase("https://api.twitch.tv/helix/", "/helix/");
	return base;
}

bool Twitch::configured() const
{
	return QString(LS_TWITCH_CLIENT_ID).size() > 0;
}

bool Twitch::isLinked() const
{
	return loadTokens().valid() && !setting("user_id").isEmpty();
}

QString Twitch::accountName() const
{
	return setting("login");
}

QList<QPair<QByteArray, QByteArray>> Twitch::auth(const QString &token) const
{
	return {{"Authorization", "Bearer " + token.toUtf8()}, {"Client-Id", QByteArray(LS_TWITCH_CLIENT_ID)}};
}

void Twitch::link(QWidget *)
{
	if (!configured()) {
		emit linkFailed(QStringLiteral("مفتاح تطبيق تويتش مش مضاف لهالنسخة من البرنامج."));
		return;
	}
	QUrlQuery form;
	form.addQueryItem("client_id", LS_TWITCH_CLIENT_ID);
	form.addQueryItem("scopes", kScopes);
	Net::postForm(QUrl("https://id.twitch.tv/oauth2/device"), form, {},
		      [this](bool ok, int, const QJsonObject &d, const QString &err) {
			      if (!ok) {
				      emit linkFailed(err);
				      return;
			      }
			      const QString deviceCode = d["device_code"].toString();
			      emit linkProgress(QStringLiteral("انفتح المتصفح. إذا طلب رمز، اكتب: %1").arg(d["user_code"].toString()));
			      emit linkCode(d["user_code"].toString(), d["verification_uri"].toString());
			      QDesktopServices::openUrl(QUrl(d["verification_uri"].toString()));

			      if (m_poller) {
				      m_poller->stop();
				      m_poller->deleteLater();
			      }
			      m_poller = new DevicePoller(d["interval"].toInt(5), d["expires_in"].toInt(1800), [this, deviceCode](auto done) {
				      QUrlQuery f;
				      f.addQueryItem("client_id", LS_TWITCH_CLIENT_ID);
				      f.addQueryItem("scopes", kScopes);
				      f.addQueryItem("device_code", deviceCode);
				      f.addQueryItem("grant_type", "urn:ietf:params:oauth:grant-type:device_code");
				      Net::postForm(QUrl("https://id.twitch.tv/oauth2/token"), f, {},
						    [this, done](bool ok2, int, const QJsonObject &b, const QString &err2) {
							    if (!ok2) {
								    if (err2.contains("pending") || err2.contains("slow")) { // keep asking
									    done(false);
									    return;
								    }
								    done(true);
								    emit linkFailed(err2);
								    return;
							    }
							    done(true);
							    const TokenSet t = TokenSet::fromReply(b);
							    saveTokens(t);
							    Net::getJson(QUrl(helix() + "users"), auth(t.access),
									 [this](bool ok3, int, const QJsonObject &u, const QString &err3) {
										 const QJsonArray data = u["data"].toArray();
										 if (!ok3 || data.isEmpty()) {
											 clearTokens();
											 emit linkFailed(err3);
											 return;
										 }
										 setSetting("user_id", data[0].toObject()["id"].toString());
										 setSetting("login", data[0].toObject()["display_name"].toString());
										 setSetting("login_name", data[0].toObject()["login"].toString());
										 emit linkChanged();
									 });
						    });
			      }, this);
			      connect(m_poller, &DevicePoller::expired, this,
				      [this]() { emit linkFailed(QStringLiteral("انتهى وقت تسجيل الدخول بتويتش.")); });
			      m_poller->start();
		      });
}

void Twitch::checkLink()
{
	if (m_poller)
		m_poller->pollNow();
}

void Twitch::unlink()
{
	const TokenSet t = loadTokens();
	if (t.valid()) {
		QUrlQuery q;
		q.addQueryItem("client_id", LS_TWITCH_CLIENT_ID);
		q.addQueryItem("token", t.access);
		Net::postForm(QUrl("https://id.twitch.tv/oauth2/revoke"), q, {}, [](bool, int, const QJsonObject &, const QString &) {});
	}
	clearTokens();
	setSetting("user_id", {});
	setSetting("login", {});
	setSetting("login_name", {});
	emit linkChanged();
}

void Twitch::withToken(std::function<void(const QString &)> ok, std::function<void(const QString &)> fail)
{
	if (!fail)
		fail = [this](const QString &m) { emit prepareFailed(m); };
	const TokenSet t = loadTokens();
	if (!t.valid()) {
		fail(QStringLiteral("سجّل دخول بتويتش من الإعدادات ← الحسابات."));
		return;
	}
	if (!t.expired()) {
		ok(t.access);
		return;
	}
	QUrlQuery form;
	form.addQueryItem("client_id", LS_TWITCH_CLIENT_ID);
	form.addQueryItem("grant_type", "refresh_token");
	form.addQueryItem("refresh_token", t.refresh);
	Net::postForm(QUrl("https://id.twitch.tv/oauth2/token"), form, {},
		      [this, t, ok, fail](bool success, int, const QJsonObject &b, const QString &err) {
			      if (!success) {
				      fail(QStringLiteral("انتهت صلاحية دخول تويتش، سجّل دخول من جديد. (%1)").arg(err));
				      return;
			      }
			      const TokenSet fresh = TokenSet::fromReply(b, t.refresh);
			      saveTokens(fresh);
			      ok(fresh.access);
		      });
}

void Twitch::prepareStream(const StreamInfo &info)
{
	withToken([this, info](const QString &token) {
		const QString uid = setting("user_id");
		if (!info.title.isEmpty())
			Net::sendJson("PATCH", QUrl(helix() + "channels?broadcaster_id=" + uid),
				      QJsonObject{{"title", info.title.left(140)}}, auth(token),
				      [](bool, int, const QJsonObject &, const QString &) {});
		Net::getJson(QUrl(helix() + "streams/key?broadcaster_id=" + uid), auth(token),
			     [this](bool ok, int, const QJsonObject &b, const QString &err) {
				     const QJsonArray data = b["data"].toArray();
				     if (!ok || data.isEmpty()) {
					     emit prepareFailed(QStringLiteral("تويتش: ") +
								(err.isEmpty() ? QStringLiteral("ما رجّع مفتاح البث، سجّل دخول من جديد.") : err));
					     return;
				     }
				     // LS_TWITCH_INGEST: a local server for the automated tests
				     static const QString ingest = qEnvironmentVariable("LS_TWITCH_INGEST", "rtmp://live.twitch.tv/app");
				     emit prepared({ingest, data[0].toObject()["stream_key"].toString()});
				     startChat();
			     });
	});
}

void Twitch::finishStream()
{
	stopChat();
}

// ---------------------------------------------------------------- live chat

void Twitch::startChat()
{
	m_chatWanted = true;
	m_channel = setting("login_name");
	if (!m_channel.isEmpty()) {
		connectChat();
		return;
	}
	// linked with an older version: look the login name up once
	withToken(
		[this](const QString &token) {
			Net::getJson(QUrl(helix() + "users?id=" + setting("user_id")), auth(token),
				     [this](bool ok, int, const QJsonObject &u, const QString &err) {
					     const QJsonArray data = u["data"].toArray();
					     if (!ok || data.isEmpty()) {
						     emit chatNotice(QStringLiteral("تويتش: ما قدرنا نفتح التعليقات (%1)").arg(err), true);
						     return;
					     }
					     setSetting("login_name", data[0].toObject()["login"].toString());
					     m_channel = setting("login_name");
					     if (m_chatWanted)
						     connectChat();
				     });
		},
		[this](const QString &m) { emit chatNotice(m, true); });
}

void Twitch::stopChat()
{
	m_chatWanted = false;
	if (m_ircRetry)
		m_ircRetry->stop();
	if (m_irc) {
		m_irc->disconnect(this);
		m_irc->abort();
		m_irc->deleteLater();
		m_irc = nullptr;
	}
	setChatActive(false);
}

void Twitch::connectChat()
{
	if (!m_chatWanted || m_channel.isEmpty())
		return;
	if (m_irc) {
		m_irc->disconnect(this);
		m_irc->abort();
		m_irc->deleteLater();
	}
	if (!m_ircRetry) {
		m_ircRetry = new QTimer(this);
		m_ircRetry->setSingleShot(true);
		connect(m_ircRetry, &QTimer::timeout, this, &Twitch::connectChat);
	}
	m_ircBuffer.clear();
	m_irc = new QSslSocket(this);
	QSslSocket *irc = m_irc;
	connect(irc, &QSslSocket::readyRead, this, [this, irc]() {
		m_ircBuffer += irc->readAll();
		int nl;
		while ((nl = m_ircBuffer.indexOf('\n')) >= 0) {
			QByteArray line = m_ircBuffer.left(nl);
			m_ircBuffer.remove(0, nl + 1);
			if (line.endsWith('\r'))
				line.chop(1);
			if (!line.isEmpty())
				onChatLine(line);
		}
	});
	auto login = [this, irc]() {
		// read-only guest login ("justinfan"): sending goes through the API
		const QByteArray nick = "justinfan" + QByteArray::number(QRandomGenerator::global()->bounded(10000, 99999));
		irc->write("CAP REQ :twitch.tv/tags twitch.tv/commands\r\nNICK " + nick + "\r\nJOIN #" + m_channel.toUtf8() + "\r\n");
	};
	connect(irc, &QSslSocket::disconnected, this, [this, irc]() {
		if (irc != m_irc || !m_chatWanted)
			return;
		setChatActive(false);
		m_ircRetry->start(5000); // dropped: come back
	});
	connect(irc, &QSslSocket::errorOccurred, this, [this, irc](QAbstractSocket::SocketError) {
		if (irc != m_irc || !m_chatWanted)
			return;
		setChatActive(false);
		if (!m_ircRetry->isActive())
			m_ircRetry->start(5000);
	});
	// LS_IRC_MOCK=host:port: a local plain-text test server
	const QString mock = qEnvironmentVariable("LS_IRC_MOCK");
	if (!mock.isEmpty()) {
		connect(irc, &QSslSocket::connected, this, login);
		irc->connectToHost(mock.section(':', 0, 0), mock.section(':', 1).toUShort());
	} else {
		connect(irc, &QSslSocket::encrypted, this, login);
		irc->connectToHostEncrypted("irc.chat.twitch.tv", 6697);
	}
}

static QString unescapeTag(const QByteArray &v)
{
	QString out;
	const QString s = QString::fromUtf8(v);
	for (int i = 0; i < s.size(); i++) {
		if (s[i] != '\\' || i + 1 >= s.size()) {
			out += s[i];
			continue;
		}
		const QChar c = s[++i];
		out += c == 's' ? QChar(' ') : c == ':' ? QChar(';') : c == 'r' ? QChar('\r') : c == 'n' ? QChar('\n') : c;
	}
	return out;
}

// @tags :prefix COMMAND #channel :text
void Twitch::onChatLine(const QByteArray &raw)
{
	QByteArray line = raw;
	QHash<QByteArray, QString> tags;
	if (line.startsWith('@')) {
		const int sp = line.indexOf(' ');
		for (const QByteArray &kv : line.mid(1, sp - 1).split(';')) {
			const int eq = kv.indexOf('=');
			tags.insert(kv.left(eq), eq < 0 ? QString() : unescapeTag(kv.mid(eq + 1)));
		}
		line = line.mid(sp + 1);
	}
	if (line.startsWith("PING")) {
		if (m_irc)
			m_irc->write("PONG" + line.mid(4) + "\r\n");
		return;
	}
	if (line.startsWith(':'))
		line = line.mid(line.indexOf(' ') + 1);
	const int sp = line.indexOf(' ');
	const QByteArray cmd = line.left(sp);
	const int colon = line.indexOf(" :");
	const QString text = colon < 0 ? QString() : QString::fromUtf8(line.mid(colon + 2));

	if (cmd == "JOIN" || cmd == "ROOMSTATE") {
		setChatActive(true);
	} else if (cmd == "PRIVMSG") {
		ChatMessage m;
		m.platform = id();
		m.id = tags.value("id");
		m.authorId = tags.value("user-id");
		m.author = tags.value("display-name");
		m.text = text;
		if (m.text.startsWith("\x01" "ACTION ") && m.text.endsWith('\x01'))
			m.text = m.text.mid(8, m.text.size() - 9);
		const qint64 ts = tags.value("tmi-sent-ts").toLongLong();
		m.time = ts ? QDateTime::fromMSecsSinceEpoch(ts) : QDateTime::currentDateTime();
		const QString badges = tags.value("badges");
		m.owner = badges.contains("broadcaster/");
		m.mod = badges.contains("moderator/");
		if (m.author.isEmpty())
			m.author = QStringLiteral("مجهول");
		emit chatMessage(m);
	} else if (cmd == "CLEARMSG") {
		emit chatRemoved(tags.value("target-msg-id"), {});
	} else if (cmd == "CLEARCHAT") {
		if (!tags.value("target-user-id").isEmpty())
			emit chatRemoved({}, tags.value("target-user-id"));
	} else if (cmd == "RECONNECT") {
		if (m_irc)
			m_irc->abort(); // the disconnect handler comes back
	}
}

void Twitch::chatAction(const QByteArray &verb, const QString &url, const QJsonObject &body, const QString &failText,
			std::function<void()> done)
{
	withToken(
		[this, verb, url, body, failText, done](const QString &token) {
			Net::sendJson(verb, QUrl(url), body, auth(token),
				      [this, failText, done](bool ok, int status, const QJsonObject &b, const QString &err) {
					      if (ok) {
						      if (done)
							      done();
						      return;
					      }
					      QString why = err;
					      if (status == 401 && Net::errorMessage(b, {}).contains("scope", Qt::CaseInsensitive))
						      why = QStringLiteral("اربط تويتش من جديد من الإعدادات ← الحسابات، مشان تقدر ترد وتحظر من البرنامج");
					      emit chatNotice(QStringLiteral("تويتش: %1 (%2)").arg(failText, why), true);
				      });
		},
		[this](const QString &m) { emit chatNotice(m, true); });
}

void Twitch::sendChat(const QString &text, const ChatMessage &replyTo)
{
	const QString uid = setting("user_id");
	QJsonObject body{{"broadcaster_id", uid}, {"sender_id", uid}, {"message", text.left(500)}};
	if (!replyTo.id.isEmpty())
		body["reply_parent_message_id"] = replyTo.id;
	chatAction("POST", helix() + "chat/messages", body, QStringLiteral("ما انبعت الرد"), {});
}

void Twitch::deleteChat(const ChatMessage &m)
{
	const QString uid = setting("user_id");
	chatAction("DELETE", helix() + "moderation/chat?broadcaster_id=" + uid + "&moderator_id=" + uid + "&message_id=" + m.id, {},
		   QStringLiteral("ما انحذف التعليق"), [this, m]() { emit chatRemoved(m.id, {}); });
}

void Twitch::banChat(const ChatMessage &m, int seconds)
{
	const QString uid = setting("user_id");
	QJsonObject data{{"user_id", m.authorId}};
	if (seconds > 0)
		data["duration"] = seconds;
	chatAction("POST", helix() + "moderation/bans?broadcaster_id=" + uid + "&moderator_id=" + uid, QJsonObject{{"data", data}},
		   QStringLiteral("ما انحظر %1").arg(m.author), [this, m, seconds]() {
			   if (seconds == 0)
				   emit chatRemoved({}, m.authorId);
			   emit chatNotice(seconds > 0 ? QStringLiteral("تويتش: %1 ممنوع يكتب لـ %2 دقايق.").arg(m.author).arg(seconds / 60)
						       : QStringLiteral("تويتش: انحظر %1.").arg(m.author),
					   false);
		   });
}
