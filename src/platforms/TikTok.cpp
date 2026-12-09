#include "TikTok.h"

#include "ui/LivelyCef.hpp"
#include "ui/LivelyWindow.h"

#include <QCloseEvent>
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
}

void TikTok::startChat()
{
	QCef *cef = LivelyWindow::browser();
	if (!cef || username().isEmpty())
		return;
	stopChat();
	static QCefCookieManager *cookies = cef->create_cookie_manager("live_studio_tiktok", true); // a TikTok login, if one is ever needed, is kept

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
