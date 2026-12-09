#include "YouTube.h"

#include "app/BuildConfig.h"

#include <QJsonArray>
#include <QTimer>
#include <algorithm>

static const char *kAuthUrl = "https://accounts.google.com/o/oauth2/v2/auth";
static const char *kTokenUrl = "https://oauth2.googleapis.com/token";
static QString api()
{
	static const QString base = Platform::apiBase("https://www.googleapis.com/youtube/v3/", "/youtube/v3/");
	return base;
}
#define kApi api()

bool YouTube::configured() const
{
	return QString(LS_GOOGLE_CLIENT_ID).size() > 0;
}

bool YouTube::isLinked() const
{
	return loadTokens().valid();
}

QString YouTube::accountName() const
{
	return setting("channel");
}

QList<QPair<QByteArray, QByteArray>> YouTube::auth(const QString &token) const
{
	return {{"Authorization", "Bearer " + token.toUtf8()}};
}

void YouTube::link(QWidget *)
{
	if (!configured()) {
		emit linkFailed(QStringLiteral("مفاتيح يوتيوب (Google OAuth) مش مضافة لهالنسخة من البرنامج."));
		return;
	}
	LoopbackOAuth::Config cfg;
	cfg.authUrl = kAuthUrl;
	cfg.tokenUrl = kTokenUrl;
	cfg.clientId = LS_GOOGLE_CLIENT_ID;
	cfg.clientSecret = LS_GOOGLE_CLIENT_SECRET;
	cfg.scopes = {"https://www.googleapis.com/auth/youtube"};
	cfg.extraAuthParams = {{"access_type", "offline"}, {"prompt", "consent"}};

	auto *flow = new LoopbackOAuth(cfg, this);
	emit linkProgress(QStringLiteral("كمّل تسجيل الدخول بالمتصفح…"));
	connect(flow, &LoopbackOAuth::failed, this, [this, flow](const QString &m) {
		flow->deleteLater();
		emit linkFailed(m);
	});
	connect(flow, &LoopbackOAuth::finished, this, [this, flow](const TokenSet &t) {
		flow->deleteLater();
		saveTokens(t);
		Net::getJson(QUrl(QString(kApi) + "channels?part=snippet&mine=true"), auth(t.access),
			     [this](bool ok, int, const QJsonObject &body, const QString &err) {
				     const QJsonArray items = body["items"].toArray();
				     if (!ok || items.isEmpty()) {
					     clearTokens();
					     emit linkFailed(ok ? QStringLiteral("هالحساب ما إله قناة يوتيوب.") : err);
					     return;
				     }
				     setSetting("channel", items[0].toObject()["snippet"].toObject()["title"].toString());
				     emit linkChanged();
			     });
	});
	flow->start();
}

void YouTube::unlink()
{
	const TokenSet t = loadTokens();
	if (t.valid()) {
		QUrlQuery q;
		q.addQueryItem("token", t.refresh.isEmpty() ? t.access : t.refresh);
		Net::postForm(QUrl("https://oauth2.googleapis.com/revoke"), q, {}, [](bool, int, const QJsonObject &, const QString &) {});
	}
	clearTokens();
	setSetting("channel", {});
	emit linkChanged();
}

void YouTube::withToken(std::function<void(const QString &)> ok, std::function<void(const QString &)> fail)
{
	if (!fail)
		fail = [this](const QString &m) { emit prepareFailed(m); };
	TokenSet t = loadTokens();
	if (!t.valid()) {
		fail(QStringLiteral("سجّل دخول بيوتيوب من الإعدادات ← الحسابات."));
		return;
	}
	if (!t.expired()) {
		ok(t.access);
		return;
	}
	QUrlQuery form;
	form.addQueryItem("grant_type", "refresh_token");
	form.addQueryItem("refresh_token", t.refresh);
	form.addQueryItem("client_id", LS_GOOGLE_CLIENT_ID);
	form.addQueryItem("client_secret", LS_GOOGLE_CLIENT_SECRET);
	Net::postForm(QUrl(kTokenUrl), form, {}, [this, t, ok, fail](bool success, int, const QJsonObject &body, const QString &err) {
		if (!success) {
			fail(QStringLiteral("انتهت صلاحية دخول يوتيوب، سجّل دخول من جديد. (%1)").arg(err));
			return;
		}
		const TokenSet fresh = TokenSet::fromReply(body, t.refresh);
		saveTokens(fresh);
		ok(fresh.access);
	});
}

void YouTube::prepareStream(const StreamInfo &info)
{
	withToken([this, info](const QString &token) {
		// YouTube refuses titles and descriptions that contain < or >
		auto clean = [](QString t) { return t.remove('<').remove('>').trimmed(); };
		const QString title = clean(info.title);
		QJsonObject snippet{{"title", title.isEmpty() ? QStringLiteral("بث مباشر") : title.left(100)},
				    {"description", clean(info.description).left(5000)},
				    {"scheduledStartTime", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
		QJsonObject status{{"privacyStatus", info.privacy.isEmpty() ? "public" : info.privacy},
				   {"selfDeclaredMadeForKids", false}};
		QJsonObject details{{"enableAutoStart", true}, {"enableAutoStop", true}, {"latencyPreference", "normal"}};
		QJsonObject broadcast{{"snippet", snippet}, {"status", status}, {"contentDetails", details}};

		Net::sendJson("POST", QUrl(QString(kApi) + "liveBroadcasts?part=snippet,status,contentDetails"), broadcast,
			      auth(token), [this, token, info](bool ok, int, const QJsonObject &b, const QString &err) {
				      if (!ok) {
					      emit prepareFailed(QStringLiteral("يوتيوب: ") + err);
					      return;
				      }
				      m_broadcastId = b["id"].toString();
				      const QString chatId = b["snippet"].toObject()["liveChatId"].toString();
				      // a later step failed: take the empty broadcast off the channel again
				      auto drop = [this, token](const QString &id, const QString &why) {
					      Net::sendJson("DELETE", QUrl(QString(kApi) + "liveBroadcasts?id=" + id), {}, auth(token),
							    [](bool, int, const QJsonObject &, const QString &) {});
					      emit prepareFailed(QStringLiteral("يوتيوب: ") + why);
				      };
				      QJsonObject stream{
					      {"snippet", QJsonObject{{"title", "live.studio"}}},
					      {"cdn", QJsonObject{{"frameRate", "variable"},
								  {"ingestionType", "rtmp"},
								  {"resolution", "variable"}}},
					      {"contentDetails", QJsonObject{{"isReusable", false}}}};
				      Net::sendJson(
					      "POST", QUrl(QString(kApi) + "liveStreams?part=snippet,cdn,contentDetails"), stream,
					      auth(token), [this, token, drop, chatId](bool ok2, int, const QJsonObject &s, const QString &err2) {
						      if (!ok2) {
							      drop(m_broadcastId, err2);
							      return;
						      }
						      const QJsonObject ingest = s["cdn"].toObject()["ingestionInfo"].toObject();
						      StreamEndpoint ep;
						      ep.server = ingest["rtmpsIngestionAddress"].toString();
						      if (ep.server.isEmpty())
							      ep.server = ingest["ingestionAddress"].toString();
						      ep.key = ingest["streamName"].toString();
						      const QString bind = QString(kApi) + "liveBroadcasts/bind?part=id&id=" +
									   m_broadcastId + "&streamId=" + s["id"].toString();
						      Net::sendJson("POST", QUrl(bind), {}, auth(token),
								    [this, ep, drop, chatId](bool ok3, int, const QJsonObject &, const QString &err3) {
									    if (!ok3) {
										    drop(m_broadcastId, err3);
										    return;
									    }
									    emit prepared(ep);
									    startChat(chatId);
								    });
					      });
			      });
	});
}

void YouTube::finishStream()
{
	stopChat();
	m_broadcastId.clear();
}

// ---------------------------------------------------------------- live chat
// liveChat/messages is polled at the pace YouTube asks for, but never faster
// than every 5 s: each read costs API quota (10,000 units a day by default).

void YouTube::startChat(const QString &liveChatId)
{
	stopChat();
	if (liveChatId.isEmpty()) {
		emit chatNotice(QStringLiteral("يوتيوب: التعليقات مسكّرة بهالبث."), true);
		return;
	}
	m_chatId = liveChatId;
	m_chatPage.clear();
	m_chatFails = 0;
	if (!m_chatTimer) {
		m_chatTimer = new QTimer(this);
		m_chatTimer->setSingleShot(true);
		connect(m_chatTimer, &QTimer::timeout, this, &YouTube::pollChat);
	}
	setChatActive(true);
	m_chatTimer->start(3000);
}

void YouTube::stopChat()
{
	if (m_chatTimer)
		m_chatTimer->stop();
	m_chatId.clear();
	setChatActive(false);
}

void YouTube::pollChat()
{
	const QString chatId = m_chatId;
	if (chatId.isEmpty())
		return;
	auto again = [this, chatId](int ms) {
		if (m_chatId == chatId)
			m_chatTimer->start(ms);
	};
	withToken(
		[this, chatId, again](const QString &token) {
			QString url = kApi + "liveChat/messages?part=snippet,authorDetails&maxResults=200&liveChatId=" + chatId;
			if (!m_chatPage.isEmpty())
				url += "&pageToken=" + m_chatPage;
			Net::getJson(QUrl(url), auth(token), [this, chatId, again](bool ok, int status, const QJsonObject &b, const QString &err) {
				if (m_chatId != chatId)
					return; // stopped meanwhile
				if (!ok) {
					const QString reason = b["error"].toObject()["errors"].toArray().at(0).toObject()["reason"].toString();
					if (reason == "liveChatEnded") {
						stopChat();
						return;
					}
					// the chat opens a little after the stream goes live: keep trying quietly at first
					if (++m_chatFails == 6)
						emit chatNotice(QStringLiteral("يوتيوب: ما قدرنا نقرا التعليقات (%1)").arg(err), true);
					again(status == 403 && reason.contains("quota") ? 60000 : 10000);
					return;
				}
				m_chatFails = 0;
				m_chatPage = b["nextPageToken"].toString();
				for (const QJsonValue &v : b["items"].toArray()) {
					const QJsonObject sn = v["snippet"].toObject();
					const QJsonObject a = v["authorDetails"].toObject();
					const QString type = sn["type"].toString();
					if (type == "messageDeletedEvent") {
						emit chatRemoved(sn["messageDeletedDetails"].toObject()["deletedMessageId"].toString(), {});
						continue;
					}
					if (type == "userBannedEvent") {
						emit chatRemoved({}, sn["userBannedDetails"].toObject()["bannedUserDetails"].toObject()["channelId"].toString());
						continue;
					}
					const QString text = sn["displayMessage"].toString();
					if (text.isEmpty())
						continue;
					ChatMessage m;
					m.platform = id();
					m.id = v["id"].toString();
					m.authorId = a["channelId"].toString();
					m.author = a["displayName"].toString();
					m.text = text;
					m.time = QDateTime::fromString(sn["publishedAt"].toString(), Qt::ISODate);
					m.owner = a["isChatOwner"].toBool();
					m.mod = a["isChatModerator"].toBool();
					emit chatMessage(m);
				}
				if (!b["offlineAt"].toString().isEmpty()) {
					stopChat();
					return;
				}
				again(std::max(5000, b["pollingIntervalMillis"].toInt(5000)));
			});
		},
		[this, again](const QString &m) {
			emit chatNotice(m, true);
			again(30000);
		});
}

void YouTube::sendChat(const QString &text, const ChatMessage &replyTo)
{
	const QString chatId = m_chatId;
	if (chatId.isEmpty())
		return;
	QString t = text;
	if (!replyTo.author.isEmpty())
		t = "@" + replyTo.author + " " + t;
	withToken(
		[this, chatId, t](const QString &token) {
			QJsonObject snippet{{"liveChatId", chatId},
					    {"type", "textMessageEvent"},
					    {"textMessageDetails", QJsonObject{{"messageText", t.left(200)}}}};
			Net::sendJson("POST", QUrl(kApi + "liveChat/messages?part=snippet"), QJsonObject{{"snippet", snippet}}, auth(token),
				      [this](bool ok, int, const QJsonObject &, const QString &err) {
					      if (!ok)
						      emit chatNotice(QStringLiteral("يوتيوب: ما انبعت الرد (%1)").arg(err), true);
					      else if (m_chatTimer && m_chatTimer->isActive())
						      m_chatTimer->start(1500); // show it soon
				      });
		},
		[this](const QString &m) { emit chatNotice(m, true); });
}

void YouTube::deleteChat(const ChatMessage &msg)
{
	withToken(
		[this, msg](const QString &token) {
			Net::sendJson("DELETE", QUrl(kApi + "liveChat/messages?id=" + msg.id), {}, auth(token),
				      [this, msg](bool ok, int, const QJsonObject &, const QString &err) {
					      if (!ok) {
						      emit chatNotice(QStringLiteral("يوتيوب: ما انحذف التعليق (%1)").arg(err), true);
						      return;
					      }
					      emit chatRemoved(msg.id, {});
				      });
		},
		[this](const QString &m) { emit chatNotice(m, true); });
}

void YouTube::banChat(const ChatMessage &msg, int seconds)
{
	const QString chatId = m_chatId;
	if (chatId.isEmpty())
		return;
	withToken(
		[this, chatId, msg, seconds](const QString &token) {
			QJsonObject snippet{{"liveChatId", chatId},
					    {"type", seconds > 0 ? "temporary" : "permanent"},
					    {"bannedUserDetails", QJsonObject{{"channelId", msg.authorId}}}};
			if (seconds > 0)
				snippet["banDurationSeconds"] = seconds;
			Net::sendJson("POST", QUrl(kApi + "liveChat/bans?part=snippet"), QJsonObject{{"snippet", snippet}}, auth(token),
				      [this, msg, seconds](bool ok, int, const QJsonObject &, const QString &err) {
					      if (!ok) {
						      emit chatNotice(QStringLiteral("يوتيوب: ما انحظر %1 (%2)").arg(msg.author, err), true);
						      return;
					      }
					      if (seconds == 0)
						      emit chatRemoved({}, msg.authorId);
					      emit chatNotice(seconds > 0 ? QStringLiteral("يوتيوب: %1 ممنوع يكتب لـ %2 دقايق.").arg(msg.author).arg(seconds / 60)
									  : QStringLiteral("يوتيوب: انحظر %1.").arg(msg.author),
							      false);
				      });
		},
		[this](const QString &m) { emit chatNotice(m, true); });
}
