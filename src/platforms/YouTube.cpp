#include "YouTube.h"

#include "app/BuildConfig.h"

#include <QJsonArray>

static const char *kAuthUrl = "https://accounts.google.com/o/oauth2/v2/auth";
static const char *kTokenUrl = "https://oauth2.googleapis.com/token";
static const char *kApi = "https://www.googleapis.com/youtube/v3/";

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

void YouTube::withToken(std::function<void(const QString &)> ok)
{
	TokenSet t = loadTokens();
	if (!t.valid()) {
		emit prepareFailed(QStringLiteral("سجّل دخول بيوتيوب من الإعدادات ← الحسابات."));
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
	Net::postForm(QUrl(kTokenUrl), form, {}, [this, t, ok](bool success, int, const QJsonObject &body, const QString &err) {
		if (!success) {
			emit prepareFailed(QStringLiteral("انتهت صلاحية دخول يوتيوب، سجّل دخول من جديد. (%1)").arg(err));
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
					      auth(token), [this, token, drop](bool ok2, int, const QJsonObject &s, const QString &err2) {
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
								    [this, ep, drop](bool ok3, int, const QJsonObject &, const QString &err3) {
									    if (!ok3)
										    drop(m_broadcastId, err3);
									    else
										    emit prepared(ep);
								    });
					      });
			      });
	});
}
