#include "Facebook.h"

#include "app/BuildConfig.h"
#include "auth/TokenStore.h"

#include <util/base.h>

#include <QDesktopServices>
#include <QJsonArray>
#include <QTimer>
#include <algorithm>

static QString graph()
{
	static const QString base = Platform::apiBase("https://graph.facebook.com/v21.0/", "/graph/");
	return base;
}
#define kGraph graph()
// pages_read_user_content + pages_manage_engagement: read, answer and remove comments on a Page's live video
static const char *kScopes = "public_profile,publish_video,pages_show_list,pages_read_engagement,pages_manage_posts,"
			     "pages_read_user_content,pages_manage_engagement";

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
	// Facebook has no refresh token: once the login runs out, the account has to be linked again
	const TokenSet t = loadTokens();
	return t.valid() && !t.expired();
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
	// a sign-in is already waiting: show the same code again. A fresh code would leave the one the user
	// already typed on Facebook's page unwatched, and the app would never notice the approval.
	if (m_poller && m_poller->active() && !m_userCode.isEmpty()) {
		emit linkCode(m_userCode, m_verifyUrl);
		m_poller->pollNow();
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
			      m_userCode = userCode;
			      m_verifyUrl = d["verification_uri"].toString();
			      emit linkProgress(QStringLiteral("انفتح المتصفح. اكتب هالرمز بصفحة فيسبوك: %1").arg(userCode));
			      emit linkCode(userCode, d["verification_uri"].toString());
			      QDesktopServices::openUrl(QUrl(d["verification_uri"].toString() + "?user_code=" + userCode));

			      if (m_poller) {
				      m_poller->stop();
				      m_poller->deleteLater();
			      }
			      m_poller = new DevicePoller(d["interval"].toInt(5), d["expires_in"].toInt(420), [this, code](auto done) {
				      QUrlQuery f;
				      f.addQueryItem("access_token", appToken());
				      f.addQueryItem("code", code);
				      Net::postForm(QUrl(QString(kGraph) + "device/login_status"), f, {},
						    [this, done](bool ok2, int status, const QJsonObject &b, const QString &err2) {
							    if (!ok2) {
								    // 1349174 = still waiting for the user, 1349172 = asking too often
								    const int sub = b["error"].toObject()["error_subcode"].toInt();
								    blog(LOG_INFO, "[facebook] login_status %d sub %d", status, sub);
								    if (sub == 1349174 || sub == 1349172) {
									    emit linkProgress(QStringLiteral("لسا فيسبوك ما أكّد الرمز %1. بصفحة فيسبوك كبّس «متابعة» لآخر شي.").arg(m_userCode));
									    done(false);
									    return;
								    }
								    // no answer at all (network hiccup, timeout): try again on the next tick
								    if (status == 0 || !b.contains("error")) {
									    done(false);
									    return;
								    }
								    done(true);
								    m_userCode.clear();
								    emit linkFailed(sub == 1349152 ? QStringLiteral("انتهت صلاحية الرمز. كبّس «تسجيل الدخول بـ Facebook» مرة تانية.") : err2);
								    return;
							    }
							    const TokenSet t = TokenSet::fromReply(b);
							    blog(LOG_INFO, "[facebook] login_status ok, token %s", t.valid() ? "yes" : "no");
							    if (!t.valid()) {
								    done(false);
								    return;
							    }
							    done(true);
							    m_userCode.clear();
							    saveTokens(t);
							    // linked from this moment: the name and the Pages fill in when they arrive
							    emit linkChanged();
							    Net::getJson(QUrl(QString(kGraph) + "me?fields=id,name&access_token=" + t.access), {},
									 [this, t](bool ok3, int, const QJsonObject &u, const QString &) {
										 if (ok3)
											 setSetting("user", u["name"].toString());
										 loadPages(t.access);
									 });
						    });
			      }, this);
			      connect(m_poller, &DevicePoller::expired, this, [this]() {
				      m_userCode.clear();
				      emit linkFailed(QStringLiteral("انتهى وقت تسجيل الدخول بفيسبوك."));
			      });
			      m_poller->start();
		      });
}

void Facebook::checkLink()
{
	if (m_poller)
		m_poller->pollNow();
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
			      m_livePage = target() == "me" ? QString() : target();
			      QString url = b["secure_stream_url"].toString();
			      if (url.isEmpty())
				      url = b["stream_url"].toString();
			      const int slash = url.lastIndexOf('/');
			      if (slash < 0) {
				      emit prepareFailed(QStringLiteral("فيسبوك: ما وصل عنوان البث."));
				      return;
			      }
			      emit prepared({url.left(slash + 1), url.mid(slash + 1)});
			      startChat();
		      });
}

void Facebook::finishStream()
{
	stopChat();
	if (m_liveId.isEmpty())
		return;
	QUrlQuery form;
	form.addQueryItem("end_live_video", "true");
	form.addQueryItem("access_token", m_liveToken);
	Net::postForm(QUrl(QString(kGraph) + m_liveId), form, {}, [](bool, int, const QJsonObject &, const QString &) {});
	m_liveId.clear();
	m_liveToken.clear();
}

// ---------------------------------------------------------------- live chat
// Comments on the live video, read every 4 s. Facebook only lets apps read and
// moderate them on Pages, not on personal profiles.

int Facebook::chatCaps() const
{
	if (target() == "me")
		return 0;
	return ChatRead | ChatSend | ChatReply | ChatDelete | ChatBan;
}

QString Facebook::chatLimit() const
{
	return QStringLiteral("تعليقات فيسبوك بتوصل للبرنامج لما تبث على صفحة، مش على الحساب الشخصي.");
}

void Facebook::startChat()
{
	stopChat();
	if (m_livePage.isEmpty())
		return;
	m_seen.clear();
	m_chatFails = 0;
	if (!m_chatTimer) {
		m_chatTimer = new QTimer(this);
		m_chatTimer->setSingleShot(true);
		connect(m_chatTimer, &QTimer::timeout, this, &Facebook::pollChat);
	}
	setChatActive(true);
	m_chatTimer->start(2000);
}

void Facebook::stopChat()
{
	if (m_chatTimer)
		m_chatTimer->stop();
	setChatActive(false);
}

void Facebook::pollChat()
{
	const QString live = m_liveId;
	if (live.isEmpty() || !chatActive())
		return;
	const QString url = kGraph + live +
			    "/comments?order=reverse_chronological&filter=stream&live_filter=no_filter&limit=50"
			    "&fields=id,message,created_time,from%7Bid,name%7D&access_token=" +
			    m_liveToken;
	Net::getJson(QUrl(url), {}, [this, live](bool ok, int, const QJsonObject &b, const QString &err) {
		if (live != m_liveId || !chatActive())
			return;
		if (!ok) {
			if (++m_chatFails == 3)
				emit chatNotice(QStringLiteral("فيسبوك: ما قدرنا نقرا التعليقات (%1)").arg(err), true);
			m_chatTimer->start(10000);
			return;
		}
		m_chatFails = 0;
		QJsonArray data = b["data"].toArray();
		for (int i = data.size() - 1; i >= 0; i--) { // oldest first
			const QJsonObject c = data[i].toObject();
			const QString cid = c["id"].toString();
			if (cid.isEmpty() || m_seen.contains(cid))
				continue;
			m_seen.insert(cid);
			ChatMessage m;
			m.platform = id();
			m.id = cid;
			const QJsonObject from = c["from"].toObject();
			m.authorId = from["id"].toString();
			m.author = from["name"].toString();
			if (m.author.isEmpty())
				m.author = QStringLiteral("مستخدم فيسبوك");
			m.text = c["message"].toString();
			QString when = c["created_time"].toString(); // 2024-05-01T12:00:00+0000
			if (when.size() > 5 && (when[when.size() - 5] == '+' || when[when.size() - 5] == '-'))
				when.insert(when.size() - 2, ':');
			m.time = QDateTime::fromString(when, Qt::ISODate);
			if (!m.time.isValid())
				m.time = QDateTime::currentDateTime();
			m.owner = !m.authorId.isEmpty() && m.authorId == m_livePage;
			if (!m.text.isEmpty())
				emit chatMessage(m);
		}
		m_chatTimer->start(4000);
	});
}

void Facebook::sendChat(const QString &text, const ChatMessage &replyTo)
{
	if (m_liveId.isEmpty())
		return;
	QUrlQuery form;
	form.addQueryItem("message", text.left(8000));
	form.addQueryItem("access_token", m_liveToken);
	const QString on = replyTo.id.isEmpty() ? m_liveId : replyTo.id;
	Net::postForm(QUrl(kGraph + on + "/comments"), form, {}, [this](bool ok, int, const QJsonObject &, const QString &err) {
		if (!ok)
			emit chatNotice(QStringLiteral("فيسبوك: ما انبعت الرد (%1)").arg(err), true);
		else if (m_chatTimer && m_chatTimer->isActive())
			m_chatTimer->start(1000);
	});
}

void Facebook::deleteChat(const ChatMessage &m)
{
	Net::sendJson("DELETE", QUrl(kGraph + m.id + "?access_token=" + m_liveToken), {}, {},
		      [this, m](bool ok, int, const QJsonObject &, const QString &err) {
			      if (!ok) {
				      emit chatNotice(QStringLiteral("فيسبوك: ما انحذف التعليق (%1)").arg(err), true);
				      return;
			      }
			      emit chatRemoved(m.id, {});
		      });
}

void Facebook::banChat(const ChatMessage &m, int)
{
	if (m_livePage.isEmpty() || m.authorId.isEmpty()) {
		emit chatNotice(QStringLiteral("فيسبوك ما بيعطي اسم هالشخص، فما فينا نحظره من هون. فيك تحذف تعليقه."), true);
		return;
	}
	QUrlQuery form;
	form.addQueryItem("user", m.authorId);
	form.addQueryItem("access_token", m_liveToken);
	Net::postForm(QUrl(kGraph + m_livePage + "/blocked"), form, {}, [this, m](bool ok, int, const QJsonObject &, const QString &err) {
		if (!ok) {
			emit chatNotice(QStringLiteral("فيسبوك: ما انحظر %1 (%2)").arg(m.author, err), true);
			return;
		}
		emit chatRemoved({}, m.authorId);
		emit chatNotice(QStringLiteral("فيسبوك: انحظر %1 من الصفحة.").arg(m.author), false);
	});
}
