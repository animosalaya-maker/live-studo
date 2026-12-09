#include "Twitch.h"

#include "app/BuildConfig.h"

#include <QDesktopServices>
#include <QJsonArray>

static const char *kScopes = "channel:read:stream_key channel:manage:broadcast";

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
							    Net::getJson(QUrl("https://api.twitch.tv/helix/users"), auth(t.access),
									 [this](bool ok3, int, const QJsonObject &u, const QString &err3) {
										 const QJsonArray data = u["data"].toArray();
										 if (!ok3 || data.isEmpty()) {
											 clearTokens();
											 emit linkFailed(err3);
											 return;
										 }
										 setSetting("user_id", data[0].toObject()["id"].toString());
										 setSetting("login", data[0].toObject()["display_name"].toString());
										 emit linkChanged();
									 });
						    });
			      }, this);
			      connect(m_poller, &DevicePoller::expired, this,
				      [this]() { emit linkFailed(QStringLiteral("انتهى وقت تسجيل الدخول بتويتش.")); });
			      m_poller->start();
		      });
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
	emit linkChanged();
}

void Twitch::withToken(std::function<void(const QString &)> ok)
{
	const TokenSet t = loadTokens();
	if (!t.valid()) {
		emit prepareFailed(QStringLiteral("سجّل دخول بتويتش من الإعدادات ← الحسابات."));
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
		      [this, t, ok](bool success, int, const QJsonObject &b, const QString &err) {
			      if (!success) {
				      emit prepareFailed(QStringLiteral("انتهت صلاحية دخول تويتش، سجّل دخول من جديد. (%1)").arg(err));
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
			Net::sendJson("PATCH", QUrl("https://api.twitch.tv/helix/channels?broadcaster_id=" + uid),
				      QJsonObject{{"title", info.title.left(140)}}, auth(token),
				      [](bool, int, const QJsonObject &, const QString &) {});
		Net::getJson(QUrl("https://api.twitch.tv/helix/streams/key?broadcaster_id=" + uid), auth(token),
			     [this](bool ok, int, const QJsonObject &b, const QString &err) {
				     const QJsonArray data = b["data"].toArray();
				     if (!ok || data.isEmpty()) {
					     emit prepareFailed(QStringLiteral("تويتش: ") +
								(err.isEmpty() ? QStringLiteral("ما رجّع مفتاح البث، سجّل دخول من جديد.") : err));
					     return;
				     }
				     emit prepared({"rtmp://live.twitch.tv/app", data[0].toObject()["stream_key"].toString()});
			     });
	});
}
