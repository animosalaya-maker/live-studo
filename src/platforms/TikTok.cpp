#include "TikTok.h"

#include "app/BuildConfig.h"
#include "auth/OAuth.h"
#include "auth/TokenStore.h"
#include "ui/LivelyCef.hpp"
#include "ui/LivelyWindow.h"

#include <QCloseEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QDateTime>
#include <algorithm>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QWidget>

// Runs in the live page after every load. It mutes the video, picks up the
// comments the page shows and hands them over through the page title
// ("LS1|<count>|ok|wait|<json>"), the one thing the panel browser reports back.
// TikTok marks its chat with data-e2e attributes; the class-name guesses are a
// fallback for when those change.
static const char *kScript = R"JS(
(function () {
	if (window.__lsChat) return;
	window.__lsChat = true;
	var seen = new WeakSet(), queue = [], beat = 0, found = false;
	var ITEMS = '[data-e2e="chat-message"], [data-e2e="social-message"], [class*="ChatMessageItem"], [class*="DivChatMessage"]';
	var NAMES = '[data-e2e="message-owner-name"], [class*="OwnerName"], [class*="Nickname"], [class*="UserName"]';
	var ROOMS = '[data-e2e="chat-room"], [data-e2e="comment-list"], [class*="ChatRoom"], [class*="DivChatRoom"]';
	function txt(el) { return el ? (el.innerText || el.textContent || '').replace(/\s+/g, ' ').trim() : ''; }
	function hush() {
		document.querySelectorAll('video, audio').forEach(function (v) {
			v.muted = true;
			try { v.pause(); } catch (e) {}
		});
	}
	function scan() {
		var items = document.querySelectorAll(ITEMS);
		if (items.length || document.querySelector(ROOMS)) found = true;
		items.forEach(function (it) {
			if (seen.has(it)) return;
			seen.add(it);
			if (it.querySelector('[data-e2e="social-message"]') || it.getAttribute('data-e2e') === 'social-message')
				return; // "joined", "liked", "shared": not comments
			var name = txt(it.querySelector(NAMES));
			var all = txt(it), text = all;
			if (name && text.indexOf(name) === 0) text = text.slice(name.length);
			text = text.replace(/^[\s:：·\-]+/, '').trim();
			if (!text || text === name) return;
			queue.push({ a: name, t: text });
		});
	}
	setInterval(function () {
		hush();
		scan();
		beat++;
		document.title = 'LS1|' + beat + '|' + (found ? 'ok' : 'wait') + '|' + JSON.stringify(queue.splice(0, 25));
	}, 1500);
})();
)JS";

namespace {
// Holds the hidden live page. Shown with «أدوات ← صفحة تعليقات تيك توك»;
// closing it only puts it out of sight again, the reading goes on.
class PageHost : public QWidget {
public:
	PageHost() : QWidget(nullptr, Qt::Tool) {}
	void hideAway() { move(-20000, -20000); }

protected:
	void closeEvent(QCloseEvent *e) override
	{
		e->ignore();
		hideAway();
	}
};
} // namespace

// Runs in TikTok's LIVE Producer page: finds the server URL (rtmp://…) and the
// stream key (the value next to a "Stream key" label) and hands them over
// through the title: "LSK|<server>|<key>".
static const char *kProducerScript = R"JS(
(function () {
	if (window.__lsKey) return;
	window.__lsKey = true;
	function leaf(e) { return !e.children.length; }
	function clean(v) { return (v || '').replace(/[‎‏]/g, '').trim(); }
	function keyLike(v) { return v.length >= 10 && !/\s/.test(v) && !/^rtmps?:/i.test(v) && !/^[•*●·]+$/.test(v) && !/^https?:/i.test(v); }
	setInterval(function () {
		var srv = '', key = '';
		document.querySelectorAll('input, textarea').forEach(function (e) {
			var v = clean(e.value);
			if (!srv && /^rtmps?:\/\/\S+$/i.test(v)) srv = v;
		});
		if (!srv)
			[].some.call(document.querySelectorAll('div, span, p, code'), function (e) {
				var v = clean(e.textContent);
				if (leaf(e) && /^rtmps?:\/\/\S+$/i.test(v)) { srv = v; return true; }
			});
		var labels = [].filter.call(document.querySelectorAll('label, div, span, p, h1, h2, h3, h4'), function (e) {
			return leaf(e) && /stream\s*key|مفتاح\s*البث/i.test(e.textContent || '');
		});
		labels.some(function (l) {
			var c = l;
			for (var i = 0; i < 4 && !key; i++) {
				c = c.parentElement;
				if (!c) break;
				[].some.call(c.querySelectorAll('input, textarea'), function (e) {
					var v = clean(e.value);
					if (keyLike(v)) { key = v; return true; }
				});
				if (!key)
					[].some.call(c.querySelectorAll('div, span, p, code'), function (e) {
						var v = clean(e.textContent);
						if (leaf(e) && keyLike(v)) { key = v; return true; }
					});
			}
			return !!key;
		});
		if (srv && key) document.title = 'LSK|' + srv + '|' + key;
	}, 1000);
})();
)JS";

static const char *kProducerUrl = "https://livecenter.tiktok.com/producer";

static QCefCookieManager *tiktokCookies(QCef *cef)
{
	// the TikTok login is kept between runs (producer page and live page share it)
	static QCefCookieManager *cookies = cef->create_cookie_manager("live_studio_tiktok", true);
	return cookies;
}

// no new sign from the page for this long: open it again
static const qint64 kQuietMs = 45000;
// the page never showed a chat in this time: say so (and keep trying)
static const qint64 kNoChatMs = 120000;

TikTok::TikTok(QObject *parent)
	: KeyPlatform({"tiktok", QStringLiteral("تيك توك"), "TT", QColor("#25f4ee"), QString(),
		       QStringLiteral("لحسابات تيك توك يلي عندها صلاحية البث بمفتاح.\n"
				      "خود عنوان الخادم ومفتاح البث من تيك توك والصقهن هون مرة وحدة.\n"
				      "واكتب اسم حسابك (@…) مشان تطلع تعليقات بثك بالبرنامج."),
		       Canvas::Tall, 6000, QStringLiteral("اسم حسابك (للتعليقات)")},
		      parent)
{
}

void TikTok::unlink()
{
	stopChat();
	closeProducer();
	setSetting("producer", {});
	const TokenSet t = loadTokens();
	if (t.valid() && loginConfigured()) {
		QUrlQuery q;
		q.addQueryItem("client_key", LS_TIKTOK_CLIENT_KEY);
		q.addQueryItem("client_secret", LS_TIKTOK_CLIENT_SECRET);
		q.addQueryItem("token", t.access);
		Net::postForm(QUrl("https://open.tiktokapis.com/v2/oauth/revoke/"), q, {},
			      [](bool, int, const QJsonObject &, const QString &) {});
	}
	clearTokens();
	setSetting("tt_name", {});
	KeyPlatform::unlink();
}

QString TikTok::username() const
{
	QString u = setting("username").trimmed();
	if (u.startsWith('@'))
		u.remove(0, 1);
	return u;
}

void TikTok::setUsername(const QString &name)
{
	setSetting("username", name.trimmed());
}

int TikTok::chatCaps() const
{
	return username().isEmpty() || !LivelyWindow::browser() ? 0 : ChatRead;
}

QString TikTok::chatLimit() const
{
	if (!LivelyWindow::browser())
		return QStringLiteral("قراءة تعليقات تيك توك بتشتغل بنسخة ويندوز من البرنامج.");
	return QStringLiteral("اكتب اسم حسابك على تيك توك من الإعدادات ← الحسابات ← تيك توك، مشان تطلع تعليقات بثك هون.");
}

void TikTok::prepareStream(const StreamInfo &info)
{
	if (producerMode() && LivelyWindow::browser())
		openProducer(true, nullptr); // prepared() once the page shows the new key
	else
		KeyPlatform::prepareStream(info);
	m_wanted = chatCaps() & ChatRead;
	if (m_wanted)
		QTimer::singleShot(15000, this, [this]() { // TikTok needs a moment to put the live page up
			if (m_wanted && !m_host)
				startChat();
		});
}

void TikTok::finishStream()
{
	m_wanted = false;
	stopChat();
	closeProducer();
}

void TikTok::startChat()
{
	QCef *cef = LivelyWindow::browser();
	if (!cef || username().isEmpty())
		return;
	stopChat();
	QCefCookieManager *cookies = tiktokCookies(cef);

	// a small window off the screen: the browser needs a real window to run in
	auto *host = new PageHost();
	m_host = host;
	m_host->setAttribute(Qt::WA_ShowWithoutActivating);
	m_host->setWindowTitle(QStringLiteral("صفحة تعليقات تيك توك"));
	m_host->resize(420, 760);
	host->hideAway();
	auto *v = new QVBoxLayout(m_host);
	v->setContentsMargins(0, 0, 0, 0);
	m_web = cef->create_widget(m_host, "about:blank", cookies);
	v->addWidget(m_web);
	QObject::connect(m_web, SIGNAL(titleChanged(QString)), this, SLOT(onTitle(QString)));
	m_web->setStartupScript(kScript);
	m_host->show();

	m_toldProblem = false;
	m_recent.clear();
	m_startedAt = m_lastBeat = QDateTime::currentMSecsSinceEpoch();
	reload();

	if (!m_watch) {
		m_watch = new QTimer(this);
		m_watch->setInterval(10000);
		connect(m_watch, &QTimer::timeout, this, [this]() {
			const qint64 now = QDateTime::currentMSecsSinceEpoch();
			if (!m_found && now - std::max(m_startedAt, m_lastChatSeen) > kNoChatMs)
				problem();
			// the page stalled, or still shows no live (TikTok can take a while): open it again
			if (now - m_lastBeat > kQuietMs || (!m_found && now - m_lastReload > 60000)) {
				m_lastBeat = now;
				reload();
			}
		});
	}
	m_watch->start();
}

void TikTok::reload()
{
	m_lastReload = QDateTime::currentMSecsSinceEpoch();
	m_skipRepeatsUntil = m_lastReload + 15000;
	m_found = false;
	if (m_web)
		m_web->setURL(("https://www.tiktok.com/@" + QString::fromUtf8(QUrl::toPercentEncoding(username())) + "/live").toStdString());
}

void TikTok::stopChat()
{
	if (m_watch)
		m_watch->stop();
	if (m_web) {
		m_web->closeBrowser();
		m_web = nullptr;
	}
	if (m_host) {
		m_host->deleteLater();
		m_host = nullptr;
	}
	setChatActive(false);
}

void TikTok::showChatPage()
{
	if (!m_host) {
		emit chatNotice(QStringLiteral("صفحة تعليقات تيك توك بتنفتح لما يكون البث شغّال."), true);
		return;
	}
	const QRect screen = QGuiApplication::primaryScreen()->availableGeometry();
	m_host->move(screen.center() - QPoint(210, 380));
	m_host->show();
	m_host->raise();
	m_host->activateWindow();
}

void TikTok::problem()
{
	if (m_toldProblem)
		return;
	m_toldProblem = true;
	setChatActive(false);
	emit chatNotice(QStringLiteral("تيك توك: في مشكلة حالياً، التعليقات ما عم توصل. البث نفسه شغّال عادي. "
				       "(إذا طلب تيك توك تأكيد، افتح «أدوات ← صفحة تعليقات تيك توك»)"),
			true);
}

bool TikTok::isLinked() const
{
	return producerMode() || KeyPlatform::isLinked();
}

QString TikTok::accountName() const
{
	const QString who = signedIn() && !setting("tt_name").isEmpty() ? setting("tt_name") + QStringLiteral(" · ") : QString();
	return who + keyAccountName();
}

QString TikTok::keyAccountName() const
{
	if (producerMode())
		return username().isEmpty() ? QStringLiteral("مربوط بصفحة تيك توك، المفتاح بينسحب لحاله مع كل بث")
					    : QStringLiteral("@%1 · المفتاح بينسحب لحاله مع كل بث").arg(username());
	return KeyPlatform::accountName();
}

int TikTok::prepareTimeoutMs() const
{
	return producerMode() ? 180000 : KeyPlatform::prepareTimeoutMs();
}

bool TikTok::loginConfigured() const
{
	return QString(LS_TIKTOK_CLIENT_KEY).size() > 0 && QString(LS_TIKTOK_CLIENT_SECRET).size() > 0;
}

bool TikTok::signedIn() const
{
	return loadTokens().valid();
}

void TikTok::link(QWidget *parent)
{
	if (loginConfigured() && !signedIn()) {
		QMessageBox box(parent);
		box.setWindowTitle(QStringLiteral("ربط تيك توك"));
		box.setText(QStringLiteral("سجّل دخول بحساب تيك توك"));
		box.setInformativeText(QStringLiteral("بتنفتح صفحة تيك توك بالمتصفح، بتسجّل دخول هونيك وبتوافق، وبترجع للبرنامج.\n"
						      "البرنامج ما بيشوف كلمة السر تبعك."));
		QPushButton *login = box.addButton(QStringLiteral("فوت بحساب تيك توك"), QMessageBox::AcceptRole);
		QPushButton *skip = box.addButton(QStringLiteral("بدون تسجيل دخول"), QMessageBox::ActionRole);
		box.addButton(QStringLiteral("إلغاء"), QMessageBox::RejectRole);
		box.exec();
		if (box.clickedButton() == login)
			signIn(parent);
		else if (box.clickedButton() == skip)
			chooseKeyWay(parent, {});
		return;
	}
	chooseKeyWay(parent, {});
}

void TikTok::signIn(QWidget *parent)
{
	LoopbackOAuth::Config cfg;
	cfg.authUrl = QStringLiteral("https://www.tiktok.com/v2/auth/authorize/");
	cfg.tokenUrl = QStringLiteral("https://open.tiktokapis.com/v2/oauth/token/");
	cfg.clientIdParam = QStringLiteral("client_key");
	cfg.clientId = LS_TIKTOK_CLIENT_KEY;
	cfg.clientSecret = LS_TIKTOK_CLIENT_SECRET;
	cfg.scopes = {QStringLiteral("user.info.basic")};
	cfg.scopeSeparator = QStringLiteral(",");
	cfg.port = 53682; // must match the redirect URI registered with TikTok
	cfg.redirectPath = QStringLiteral("/tiktok/callback");
	cfg.hexChallenge = true; // TikTok's desktop PKCE wants the SHA-256 in hex

	auto *flow = new LoopbackOAuth(cfg, this);
	emit linkProgress(QStringLiteral("كمّل تسجيل الدخول بتيك توك بالمتصفح…"));
	QPointer<QWidget> owner(parent);
	connect(flow, &LoopbackOAuth::failed, this, [this, flow](const QString &m) {
		flow->deleteLater();
		emit linkFailed(QStringLiteral("تيك توك: ") + m);
	});
	connect(flow, &LoopbackOAuth::finished, this, [this, flow, owner](const TokenSet &t) {
		flow->deleteLater();
		saveTokens(t);
		Net::getJson(QUrl("https://open.tiktokapis.com/v2/user/info/?fields=open_id,display_name,avatar_url"),
			     {{"Authorization", "Bearer " + t.access.toUtf8()}},
			     [this, owner](bool ok, int, const QJsonObject &body, const QString &err) {
				     const QJsonObject user = body["data"].toObject()["user"].toObject();
				     const QString name = user["display_name"].toString();
				     if (!ok || user.isEmpty()) {
					     clearTokens();
					     emit linkFailed(QStringLiteral("تيك توك: ما قدرنا نجيب معلومات الحساب. ") + err);
					     return;
				     }
				     setSetting("tt_name", name);
				     emit linkChanged();
				     chooseKeyWay(owner, QStringLiteral("أهلين %1 👋 سجّلت دخول بتيك توك.").arg(name));
			     });
	});
	flow->start();
}

void TikTok::chooseKeyWay(QWidget *parent, const QString &intro)
{
	if (!LivelyWindow::browser()) { // no built-in browser in this build
		KeyPlatform::link(parent);
		return;
	}
	QMessageBox box(parent);
	box.setWindowTitle(QStringLiteral("ربط تيك توك"));
	box.setText(intro.isEmpty() ? QStringLiteral("كيف بدك تربط تيك توك؟")
				    : intro + QStringLiteral("\nهلأ مفتاح البث: كيف بدك تجيبه؟"));
	box.setInformativeText(QStringLiteral("الأسهل: بتفوت على تيك توك مرة وحدة جوّا البرنامج، وكل ما تبلّش بث البرنامج بياخد المفتاح الجديد لحاله.\n"
					      "(بدها حساب عنده مفتاح بث بصفحة LIVE Producer تبع تيك توك)"));
	QPushButton *page = box.addButton(QStringLiteral("فوت على تيك توك (مرة وحدة)"), QMessageBox::AcceptRole);
	QPushButton *manual = box.addButton(QStringLiteral("حط المفتاح بإيدي"), QMessageBox::ActionRole);
	box.addButton(intro.isEmpty() ? QStringLiteral("إلغاء") : QStringLiteral("بعدين"), QMessageBox::RejectRole);
	box.exec();
	if (box.clickedButton() == manual) {
		setSetting("producer", {});
		KeyPlatform::link(parent);
	} else if (box.clickedButton() == page) {
		openProducer(false, parent);
	}
}

void TikTok::askUsername(QWidget *parent)
{
	QDialog dlg(parent);
	dlg.setWindowTitle(QStringLiteral("تيك توك"));
	auto *v = new QVBoxLayout(&dlg);
	auto *l = new QLabel(QStringLiteral("اكتب اسم حسابك على تيك توك، مشان تطلع تعليقات بثك بالبرنامج:"));
	l->setWordWrap(true);
	v->addWidget(l);
	auto *edit = new QLineEdit(setting("username"));
	edit->setLayoutDirection(Qt::LeftToRight);
	edit->setPlaceholderText("@name");
	v->addWidget(edit);
	auto *b = new QDialogButtonBox(QDialogButtonBox::Ok);
	b->button(QDialogButtonBox::Ok)->setText(QStringLiteral("تمام"));
	QObject::connect(b, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	v->addWidget(b);
	if (dlg.exec() == QDialog::Accepted && !edit->text().trimmed().isEmpty())
		setUsername(edit->text());
}

void TikTok::openProducer(bool forStream, QWidget *parent)
{
	QCef *cef = LivelyWindow::browser();
	if (!cef)
		return;
	closeProducer();
	m_prodForStream = forStream;
	m_prodGotKey = false;

	auto *host = new QWidget(parent, Qt::Window);
	m_prodHost = host;
	host->setAttribute(Qt::WA_DeleteOnClose);
	host->setWindowTitle(QStringLiteral("تيك توك — LIVE Producer"));
	host->resize(1100, 780);
	auto *v = new QVBoxLayout(host);
	v->setContentsMargins(8, 8, 8, 8);
	m_prodHint = new QLabel();
	m_prodHint->setWordWrap(true);
	m_prodHint->setObjectName("hint");
	v->addWidget(m_prodHint);
	m_prodWeb = cef->create_widget(host, kProducerUrl, tiktokCookies(cef));
	m_prodWeb->setStartupScript(kProducerScript);
	QObject::connect(m_prodWeb, SIGNAL(titleChanged(QString)), this, SLOT(onProducerTitle(QString)));
	v->addWidget(m_prodWeb, 1);
	m_prodHint->setText(forStream
				    ? QStringLiteral("⏳ عم ناخد مفتاح البث الجديد من تيك توك… إذا طلب منك تيك توك عنوان أو كبسة (متل Save)، كمّلها هون، "
						     "وإذا المفتاح مخفي بنجوم كبس على العين جنبه.")
				    : QStringLiteral("فوت بحسابك على تيك توك. لما يطلعلك «Server URL» و«Stream Key» البرنامج بياخدهن لحاله. "
						     "إذا طلب منك عنوان أو كبسة (متل Save) كمّلها، وإذا المفتاح مخفي بنجوم كبس على العين جنبه."));

	// the window is closed by the user: a link not finished / a stream without a key
	QObject::connect(host, &QObject::destroyed, this, [this]() {
		m_prodWeb = nullptr;
		m_prodHint = nullptr;
		if (m_prodTimeout)
			m_prodTimeout->stop();
		if (m_prodForStream && !m_prodGotKey) {
			m_prodForStream = false;
			emit prepareFailed(QStringLiteral("تيك توك: انسكّرت صفحة تيك توك قبل ما ناخد المفتاح."));
		}
	});
	if (!m_prodTimeout) {
		m_prodTimeout = new QTimer(this);
		m_prodTimeout->setSingleShot(true);
		connect(m_prodTimeout, &QTimer::timeout, this, [this]() {
			if (m_prodForStream && !m_prodGotKey) {
				m_prodForStream = false;
				emit prepareFailed(QStringLiteral("تيك توك: ما لقينا مفتاح البث بصفحة تيك توك. "
								  "تأكد إنك فايت وإنه حسابك عنده مفتاح، أو حط المفتاح بإيدك من الحسابات."));
			}
		});
	}
	if (forStream)
		m_prodTimeout->start(prepareTimeoutMs() - 5000);
	host->show();
	host->raise();
	host->activateWindow();
}

void TikTok::closeProducer()
{
	if (m_prodTimeout)
		m_prodTimeout->stop();
	m_prodForStream = false;
	if (m_prodWeb) {
		m_prodWeb->closeBrowser();
		m_prodWeb = nullptr;
	}
	if (m_prodHost)
		m_prodHost->close();
	m_prodHint = nullptr;
}

void TikTok::onProducerTitle(const QString &title)
{
	if (!title.startsWith(QStringLiteral("LSK|")) || m_prodGotKey)
		return;
	const QString srv = title.section('|', 1, 1).trimmed();
	const QString key = title.section('|', 2, -1).trimmed();
	const QUrl u(srv);
	if (!(u.scheme() == QStringLiteral("rtmp") || u.scheme() == QStringLiteral("rtmps")) || u.host().isEmpty() || key.isEmpty())
		return;
	m_prodGotKey = true;
	// kept like a typed key: the same key works for the next stream too if TikTok keeps it
	setSetting("server", srv);
	TokenStore::write("key/" + id(), key);
	if (m_prodForStream) {
		m_prodForStream = false;
		if (m_prodTimeout)
			m_prodTimeout->stop();
		if (m_prodHint)
			m_prodHint->setText(QStringLiteral("✓ أخدنا المفتاح وبلّش البث. إذا تيك توك طلب منك تكبس «Go LIVE» بهالصفحة، اكبسها هون. "
							    "فيك تصغّر هالشباك، بس لا تسكّره قبل ما تخلص."));
		emit prepared({srv, key});
		return;
	}
	// linking: done
	setSetting("producer", QStringLiteral("1"));
	QWidget *parent = m_prodHost ? m_prodHost->parentWidget() : nullptr;
	closeProducer();
	if (username().isEmpty())
		askUsername(parent);
	emit linkChanged();
	QMessageBox::information(parent, QStringLiteral("تيك توك"),
				 QStringLiteral("✓ انربط تيك توك. من هلّق كل ما تبلّش بث، البرنامج بيفتح صفحة تيك توك وبياخد المفتاح الجديد لحاله."));
}

void TikTok::onTitle(const QString &title)
{
	if (!title.startsWith("LS1|"))
		return;
	const QStringList parts = title.split('|');
	if (parts.size() < 4)
		return;
	m_lastBeat = QDateTime::currentMSecsSinceEpoch();
	if (parts[2] == "ok")
		m_lastChatSeen = m_lastBeat;
	if (parts[2] == "ok" && !m_found) {
		m_found = true;
		if (m_toldProblem) {
			m_toldProblem = false;
			emit chatNotice(QStringLiteral("تيك توك: رجعت التعليقات توصل."), false);
		}
	}
	if (m_found)
		setChatActive(true);
	const QJsonArray items = QJsonDocument::fromJson(title.section('|', 3, -1).toUtf8()).array();
	for (const QJsonValue &v : items) {
		const QString author = v["a"].toString().trimmed(), text = v["t"].toString().trimmed();
		if (text.isEmpty())
			continue;
		const QString sig = author + '\n' + text;
		if (m_lastBeat < m_skipRepeatsUntil && m_recent.contains(sig)) // already shown before the page was opened again
			continue;
		m_recent.append(sig);
		if (m_recent.size() > 300)
			m_recent.removeFirst();
		ChatMessage m;
		m.platform = id();
		m.id = "tt" + QString::number(m_nextId++);
		m.author = author.isEmpty() ? QStringLiteral("مشاهد") : author;
		m.text = text;
		m.time = QDateTime::currentDateTime();
		emit chatMessage(m);
	}
}
