#include "Facebook.h"

#include "app/BuildConfig.h"
#include "auth/TokenStore.h"

#include <QDesktopServices>
#include <QJsonArray>

static const char *kGraph = "https://graph.facebook.com/v21.0/";
static const char *kScopes = "public_profile,publish_video,pages_show_list,pages_read_engagement,pages_manage_posts";

bool Facebook::configured() const
{
	return QString(LS_FACEBOOK_APP_ID).size() > 0 && QString(LS_FACEBOOK_CLIENT_TOKEN).size() > 0;
}

QString Facebook::appToken() const
{
	return QString(LS_FACEBOOK_APP_ID) + '|' + QString(LS_FACEBOOK_CLIENT_TOKEN);
}

bool Facebook::isLinked() const
{
	return loadTokens().valid();
}

QString Facebook::accountName() const
{
	const QString t = target();
	for (const Target &x : targets())
		if (x.id == t)
			return x.name;
	return setting("user");
}

QList<Facebook::Target> Facebook::targets() const
{
	QList<Target> out;
	out.append({"me", setting("user", QStringLiteral("حسابي الشخصي"))});
	const QJsonArray pages = QJsonDocument::fromJson(TokenStore::read("oauth/facebook-pages").toUtf8()).array();
	for (const QJsonValue &v : pages)
		out.append({v["id"].toString(), v["name"].toString()});
	return out;
}

QString Facebook::tokenFor(const QString &targetId) const
{
	if (targetId == "me")
		return loadTokens().access;
	const QJsonArray pages = QJsonDocument::fromJson(TokenStore::read("oauth/facebook-pages").toUtf8()).array();
	for (const QJsonValue &v : pages)
		if (v["id"].toString() == targetId)
			return v["access_token"].toString();
	return {};
}

void Facebook::loadPages(const QString &userToken)
{
	Net::getJson(QUrl(QString(kGraph) + "me/accounts?fields=id,name,access_token&access_token=" + userToken), {},
		     [this](bool ok, int, const QJsonObject &b, const QString &) {
			     if (ok)
				     TokenStore::write("oauth/facebook-pages",
						       QString::fromUtf8(QJsonDocument(b["data"].toArray()).toJson(QJsonDocument::Compact)));
			     emit linkChanged();
		     });
}

void Facebook::link(QWidget *)
{
	if (!configured()) {
		emit linkFailed(QStringLiteral("مفاتيح تطبيق فيسبوك (Meta) مش مضافة لهالنسخة من البرنامج."));
		return;
	}
	QUrlQuery form;
	form.addQueryItem("access_token", appToken());
	form.addQueryItem("scope", kScopes);
	Net::postForm(QUrl(QString(kGraph) + "device/login"), form, {},
		      [this](bool ok, int, const QJsonObject &d, const QString &err) {
			      if (!ok) {
				      emit linkFailed(err);
				      return;
			      }
			      const QString code = d["code"].toString();
			      const QString userCode = d["user_code"].toString();
			      emit linkProgress(QStringLiteral("انفتح المتصفح. اكتب هالرمز بصفحة فيسبوك: %1").arg(userCode));
			      QDesktopServices::openUrl(QUrl(d["verification_uri"].toString() + "?user_code=" + userCode));

			      if (m_poller)
				      m_poller->deleteLater();
			      m_poller = new DevicePoller(d["interval"].toInt(5), d["expires_in"].toInt(420), [this, code](auto done) {
				      QUrlQuery f;
				      f.addQueryItem("access_token", appToken());
				      f.addQueryItem("code", code);
				      Net::postForm(QUrl(QString(kGraph) + "device/login_status"), f, {},
						    [this, done](bool ok2, int, const QJsonObject &b, const QString &err2) {
							    if (!ok2) {
								    // 1349174 = still waiting for the user
								    const int sub = b["error"].toObject()["error_subcode"].toInt();
								    if (sub == 1349174 || sub == 1349172) {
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
							    Net::getJson(QUrl(QString(kGraph) + "me?fields=id,name&access_token=" + t.access), {},
									 [this, t](bool ok3, int, const QJsonObject &u, const QString &) {
										 if (ok3)
											 setSetting("user", u["name"].toString());
										 loadPages(t.access);
									 });
						    });
			      }, this);
			      connect(m_poller, &DevicePoller::expired, this,
				      [this]() { emit linkFailed(QStringLiteral("انتهى وقت تسجيل الدخول بفيسبوك.")); });
			      m_poller->start();
		      });
}

void Facebook::unlink()
{
	clearTokens();
	TokenStore::remove("oauth/facebook-pages");
	setSetting("user", {});
	setSetting("target", "me");
	emit linkChanged();
}

void Facebook::prepareStream(const StreamInfo &info)
{
	const QString t = target();
	const QString token = tokenFor(t);
	if (token.isEmpty()) {
		emit prepareFailed(QStringLiteral("سجّل دخول بفيسبوك من الإعدادات ← الحسابات."));
		return;
	}
	QUrlQuery form;
	form.addQueryItem("status", "LIVE_NOW");
	form.addQueryItem("title", info.title);
	form.addQueryItem("description", info.description.isEmpty() ? info.title : info.description);
	form.addQueryItem("access_token", token);
	Net::postForm(QUrl(QString(kGraph) + t + "/live_videos"), form, {},
		      [this, token](bool ok, int, const QJsonObject &b, const QString &err) {
			      if (!ok) {
				      emit prepareFailed(QStringLiteral("فيسبوك: ") + err);
				      return;
			      }
			      m_liveId = b["id"].toString();
			      m_liveToken = token;
			      QString url = b["secure_stream_url"].toString();
			      if (url.isEmpty())
				      url = b["stream_url"].toString();
			      const int slash = url.lastIndexOf('/');
			      if (slash < 0) {
				      emit prepareFailed(QStringLiteral("فيسبوك: ما وصل عنوان البث."));
				      return;
			      }
			      emit prepared({url.left(slash + 1), url.mid(slash + 1)});
		      });
}

void Facebook::finishStream()
{
	if (m_liveId.isEmpty())
		return;
	QUrlQuery form;
	form.addQueryItem("end_live_video", "true");
	form.addQueryItem("access_token", m_liveToken);
	Net::postForm(QUrl(QString(kGraph) + m_liveId), form, {}, [](bool, int, const QJsonObject &, const QString &) {});
	m_liveId.clear();
	m_liveToken.clear();
}

void Facebook::cloudToken(std::function<void(const QString &)> ok, std::function<void(const QString &)> fail)
{
	const QString t = loadTokens().access; // long-lived user token
	if (t.isEmpty())
		fail(QStringLiteral("سجّل دخول بفيسبوك من جديد"));
	else
		ok(t);
}
