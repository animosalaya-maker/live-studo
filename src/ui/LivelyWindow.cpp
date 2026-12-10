#include "LivelyWindow.h"

#include "LivelyCef.hpp"
#include "Theme.h"
#include "app/CloudSync.h"
#include "app/Settings.h"
#include "obs/ObsCore.h"

#include <cstring>
#include <QDateTime>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPointer>
#include <QPushButton>
#include <QToolButton>
#include <QUrl>
#include <QUrlQuery>
#include <QVBoxLayout>

static QCef *s_cef = nullptr;
static QCefCookieManager *s_cookies = nullptr;
static QPointer<LivelyWindow> s_window;
static QString s_webAccount; // the Livey account the built-in browser was logged in with

// Google refuses (or leaves blank and stuck) its sign-in window inside an app's
// browser, so on the Livey login page the Google button is swapped for one that
// signs in through the real browser (the app's own Livey sign-in): the page asks
// the app by setting the title. YouTube linking goes to the real browser too.
static const char *kPageScript = R"JS((function(){
if(window.__ls)return;window.__ls=1;
var ask=function(m){var t=document.title;document.title=m;setTimeout(function(){document.title=t},300)};
if(location.pathname==='/login'){
 var s=document.createElement('style');s.textContent='#gbtn{display:none!important}#appG{display:none!important}';document.head.appendChild(s);
 var g=document.getElementById('gbtn');
 if(g){var b=document.createElement('button');b.type='button';b.className='btn';b.style.width='100%';
  b.textContent='🌐 فوت بجوجل من المتصفح';
  var n=document.createElement('div');n.className='help';n.style.marginTop='6px';
  b.onclick=function(){ask('LS|signin');n.textContent='⏳ سجّل دخول بالمتصفح اللي انفتح، وارجع لهون…'};
  g.parentNode.insertBefore(b,g);g.parentNode.insertBefore(n,g)}}
if(location.pathname==='/app'&&/^#ls-(editor|add)$/.test(location.hash)){
 var want=location.hash.slice(4),tries=0;history.replaceState(null,'','/app');
 var tm=setInterval(function(){tries++;
  var ready=false;try{ready=typeof go==='function'&&typeof ME!=='undefined'&&!!ME&&typeof ov==='function'}catch(x){}
  if(!ready){if(tries>60)clearInterval(tm);return}
  clearInterval(tm);go('editor');
  if(want==='add'){var s={};try{s=(typeof S!=='undefined'&&S&&S.scene2)||{}}catch(x){}
   var w=s.W||(typeof EW==='number'?EW:1080),h=s.H||(typeof EH==='number'?EH:1920);ask('LS|add|'+w+'|'+h+'|'+ov('scene2'))}
 },500)}
document.addEventListener('click',function(e){var a=e.target.closest&&e.target.closest('a[href^="/api/connect/youtube"]');
 if(a){e.preventDefault();ask('LS|open|'+a.href)}},true);
})();)JS";

static const char *key(LivelyWindow::Section s)
{
	return s == LivelyWindow::Scenes ? "lively/scenes_url" : "lively/packages_url";
}

QString LivelyWindow::url(Section section)
{
	// livey.live is the Livey site; until it has separate addresses for the two
	// sections, both open the site and the user moves around it inside the window
	return Settings::get().text(key(section), QStringLiteral("https://livey.live/"));
}

void LivelyWindow::setUrl(Section section, const QString &url)
{
	Settings::get().setValue(key(section), url.trimmed());
}

static QCef *cef()
{
	if (!s_cef) {
		s_cef = obs_browser_init_panel();
		if (s_cef && !s_cef->init_browser())
			s_cef = nullptr;
		if (s_cef) {
			s_cef->wait_for_browser_init();
			s_cookies = s_cef->create_cookie_manager("live_studio_lively", true);
		}
	}
	return s_cef;
}

QCef *LivelyWindow::browser()
{
	return cef();
}

void LivelyWindow::open(Section section, QWidget *parent)
{
	QString address = url(section);
	if (address.isEmpty()) {
		bool ok = false;
		address = QInputDialog::getText(parent, QStringLiteral("لايفي"),
						section == Scenes ? QStringLiteral("رابط صفحة المشاهد على موقع لايفي:")
								  : QStringLiteral("رابط صفحة الباكجات على موقع لايفي:"),
						QLineEdit::Normal, QStringLiteral("https://"), &ok)
				  .trimmed();
		if (!ok || address.isEmpty() || address == QStringLiteral("https://"))
			return;
		if (!address.contains("://"))
			address.prepend("https://");
		setUrl(section, address);
	}
	if (!cef()) {
		// no built-in browser in this build: fall back to the system one
		QDesktopServices::openUrl(QUrl(address));
		return;
	}
	if (!s_window)
		s_window = new LivelyWindow(parent);
	s_window->show(section);
}

void LivelyWindow::openEditor(QWidget *parent, bool addToStream)
{
	// a new query each time: the page loads again (and its script runs) even when it is already open
	openPath(QStringLiteral("/app?s=%1#ls-%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(addToStream ? "add" : "editor"), parent);
}

void LivelyWindow::openPath(const QString &path, QWidget *parent)
{
	const QString address = CloudSync::server() + path;
	if (!cef()) {
		QDesktopServices::openUrl(QUrl(address));
		return;
	}
	if (!s_window)
		s_window = new LivelyWindow(parent);
	s_window->load(address);
	s_window->QDialog::show();
	s_window->raise();
	s_window->activateWindow();
}

void LivelyWindow::load(const QString &address)
{
	m_currentUrl = address;
	CloudSync &cloud = CloudSync::get();
	const QUrl url(address), site(CloudSync::server());
	if (!cloud.signedIn() || s_webAccount == cloud.accountKey() || url.host() != site.host()) {
		m_web->setURL(address.toStdString());
		return;
	}
	// first page this run: log the window in to the app's Livey account, then go on to the page
	const QString key = cloud.accountKey();
	QPointer<LivelyWindow> self(this);
	cloud.webCode([self, address, url, key](const QString &code) {
		if (!self)
			return;
		if (code.isEmpty()) {
			self->m_web->setURL(address.toStdString());
			return;
		}
		s_webAccount = key;
		QString next = url.path().isEmpty() ? QStringLiteral("/") : url.path();
		if (url.hasQuery())
			next += "?" + url.query(QUrl::FullyEncoded);
		if (url.hasFragment())
			next += "#" + url.fragment(QUrl::FullyEncoded);
		const QString login = CloudSync::server() + "/api/studio/web?code=" + code +
				      "&next=" + QString::fromLatin1(QUrl::toPercentEncoding(next));
		self->m_web->setURL(login.toStdString());
	});
}

LivelyWindow::LivelyWindow(QWidget *parent) : QDialog(parent)
{
	setWindowTitle(QStringLiteral("لايفي"));
	setAttribute(Qt::WA_DeleteOnClose);
	setWindowFlag(Qt::WindowMaximizeButtonHint);
	resize(1200, 800);

	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(8, 8, 8, 8);
	v->setSpacing(6);

	auto *bar = new QHBoxLayout();
	bar->setSpacing(6);
	auto *scenes = new QPushButton(QStringLiteral("المشاهد"));
	auto *packages = new QPushButton(QStringLiteral("الباكجات"));
	auto *reload = new QPushButton(QStringLiteral("تحديث"));
	auto *zoomIn = Theme::iconButton("plus", QStringLiteral("تكبير"));
	auto *zoomOut = Theme::iconButton("minus", QStringLiteral("تصغير"));
	m_title = new QLabel();
	m_title->setObjectName("muted");
	m_title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
	auto *add = new QPushButton(QStringLiteral("＋ أضف مشهدي للبث"));
	add->setObjectName("primary");
	add->setToolTip(QStringLiteral("بينحط مشهدك اللي عملته بلايفي (نفس «انسخ رابط المشهد») بالمشهد الحالي فوق كل شي"));
	bar->addWidget(scenes);
	bar->addWidget(packages);
	bar->addWidget(reload);
	bar->addWidget(zoomIn);
	bar->addWidget(zoomOut);
	bar->addWidget(m_title, 1);
	bar->addWidget(add);
	v->addLayout(bar);

	m_web = cef()->create_widget(this, "about:blank", s_cookies); // show() / load() pick the page
	m_web->allowAllPopups(true); // sign-in pages open in pop-ups
	v->addWidget(m_web, 1);

	m_web->setStartupScript(kPageScript);
	connect(m_web, SIGNAL(titleChanged(QString)), this, SLOT(onTitle(QString)));
	// remember where the user is, for "add to the stream"
	connect(m_web, SIGNAL(urlChanged(QString)), this, SLOT(onUrlChanged(QString)));

	connect(scenes, &QPushButton::clicked, this, [this]() { show(Scenes); });
	connect(packages, &QPushButton::clicked, this, [this]() {
		if (url(Packages).isEmpty())
			open(Packages, parentWidget());
		else
			show(Packages);
	});
	connect(reload, &QPushButton::clicked, this, [this]() { m_web->reloadPage(); });
	connect(zoomIn, &QToolButton::clicked, this, [this]() { m_web->zoomPage(1); });
	connect(zoomOut, &QToolButton::clicked, this, [this]() { m_web->zoomPage(-1); });
	connect(add, &QPushButton::clicked, this, &LivelyWindow::addCurrentPageToStream);
}

void LivelyWindow::onUrlChanged(const QString &url)
{
	m_currentUrl = url;
	const QUrl u(url);
	if (u.host() != QUrl(CloudSync::server()).host() || u.path() != QStringLiteral("/login"))
		return;
	// the page wants a login: where to go after it
	QString next = QUrlQuery(u).queryItemValue(QStringLiteral("next"), QUrl::FullyDecoded);
	if (!next.startsWith('/') || next.startsWith(QStringLiteral("//")))
		next = QStringLiteral("/app");
	m_afterLogin = CloudSync::server() + next;
	// the app is signed in but the page lost its login: log it in again (once)
	CloudSync &cloud = CloudSync::get();
	if (cloud.signedIn() && s_webAccount == cloud.accountKey()) {
		s_webAccount.clear();
		load(m_afterLogin);
	}
}

void LivelyWindow::onTitle(const QString &title)
{
	if (!title.startsWith(QStringLiteral("LS|"))) {
		m_title->setText(title);
		return;
	}
	if (title == QStringLiteral("LS|signin")) {
		CloudSync &cloud = CloudSync::get();
		if (cloud.signedIn()) { // already signed in: just log the page in
			s_webAccount.clear();
			load(m_afterLogin.isEmpty() ? CloudSync::server() + "/app" : m_afterLogin);
			return;
		}
		if (cloud.signingIn()) { // already waiting: show the browser page again
			cloud.signIn();
			return;
		}
		QPointer<LivelyWindow> self(this);
		auto *once = new QObject(this);
		connect(&cloud, &CloudSync::accountChanged, once, [self, once]() {
			CloudSync &c = CloudSync::get();
			if (c.signingIn())
				return;
			once->deleteLater();
			if (self && c.signedIn()) {
				s_webAccount.clear();
				self->load(self->m_afterLogin.isEmpty() ? CloudSync::server() + "/app" : self->m_afterLogin);
				self->raise();
				self->activateWindow();
			}
		});
		cloud.signIn();
		return;
	}
	if (title.startsWith(QStringLiteral("LS|add|"))) {
		const int w = title.section('|', 2, 2).toInt(), h = title.section('|', 3, 3).toInt();
		const QUrl u(title.section('|', 4, -1));
		if (w < 100 || h < 100 || w > 4096 || h > 4096 || u.host() != QUrl(CloudSync::server()).host() ||
		    u.path() != QStringLiteral("/overlay")) {
			QMessageBox::information(this, QStringLiteral("لايفي"),
						 QStringLiteral("افتح لوحة التحكم بلايفي (وإنت فايت بحسابك) وبعدين كبس «أضف للبث»."));
			return;
		}
		addPage(u.toString(), w, h);
		return;
	}
	if (title.startsWith(QStringLiteral("LS|open|"))) {
		// only Livey's own pages go to the real browser
		const QUrl u(title.mid(8));
		if (u.scheme() == QStringLiteral("https") && u.host() == QUrl(CloudSync::server()).host())
			QDesktopServices::openUrl(u);
	}
}

void LivelyWindow::show(Section section)
{
	load(url(section));
	QDialog::show();
	raise();
	activateWindow();
}

void LivelyWindow::addCurrentPageToStream()
{
	const QString page = m_currentUrl.isEmpty() ? url(Scenes) : m_currentUrl;
	if (page.isEmpty())
		return;
	const QUrl u(page);
	if (u.host() == QUrl(CloudSync::server()).host() && u.path() != QStringLiteral("/overlay")) {
		// the Livey dashboard itself is no overlay: ask the page for its scene link
		// (the one «انسخ رابط المشهد» copies) and its size; onTitle() adds it
		m_web->executeJavaScript(
			"(function(){var t=document.title,m='LS|add|0|0|';try{var s=(typeof S!=='undefined'&&S&&S.scene2)||{};"
			"var w=s.W||(typeof EW==='number'?EW:1080),h=s.H||(typeof EH==='number'?EH:1920);"
			"m='LS|add|'+w+'|'+h+'|'+ov('scene2')}catch(e){}document.title=m;setTimeout(function(){document.title=t},300)})()");
		return;
	}
	addPage(page, 1920, 1080);
}

void LivelyWindow::addPage(const QString &page, int width, int height)
{
	// already in this scene: don't put a second copy on top
	for (Canvas c : {Canvas::Wide, Canvas::Tall})
		for (obs_sceneitem_t *it : ObsCore::get().items(c)) {
			obs_source_t *s = obs_sceneitem_get_source(it);
			if (strcmp(obs_source_get_unversioned_id(s), "browser_source") != 0)
				continue;
			OBSDataAutoRelease st = obs_source_get_settings(s);
			if (QString::fromUtf8(obs_data_get_string(st, "url")) == page) {
				// one Livey scene shows everything added on the site: refresh it instead of a second copy
				if (obs_data_get_int(st, "width") != width || obs_data_get_int(st, "height") != height) {
					OBSDataAutoRelease upd = obs_data_create();
					obs_data_set_int(upd, "width", width);
					obs_data_set_int(upd, "height", height);
					obs_source_update(s, upd);
				}
				if (obs_properties_t *props = obs_source_properties(s)) {
					if (obs_property_t *p = obs_properties_get(props, "refreshnocache"))
						obs_property_button_clicked(p, s);
					obs_properties_destroy(props);
				}
				for (Canvas cc : {Canvas::Wide, Canvas::Tall})
					for (obs_sceneitem_t *other : ObsCore::get().items(cc))
						if (obs_sceneitem_get_source(other) == s)
							obs_sceneitem_set_visible(other, true);
				QMessageBox::information(this, QStringLiteral("لايفي"),
							 QStringLiteral("مشهد لايفي موجود بالبث، وتحدّث هلأ ✅\n"
									"كل شي بتضيفه هون بيطلع بنفس المشهد: بس كبّس «حفظ» بلايفي."));
				return;
			}
		}
	OBSDataAutoRelease settings = obs_data_create();
	obs_data_set_string(settings, "url", page.toUtf8().constData());
	obs_data_set_int(settings, "width", width);
	obs_data_set_int(settings, "height", height);
	obs_data_set_bool(settings, "reroute_audio", true); // alert sounds go through the mixer
	obs_source_t *src = ObsCore::get().addSource("browser_source", QStringLiteral("مشهد لايفي"), settings);
	if (!src) {
		QMessageBox::warning(this, QStringLiteral("لايفي"), QStringLiteral("ما قدرت ضيف الصفحة. تأكد إنه في مشهد مفتوح."));
		return;
	}
	QMessageBox::information(this, QStringLiteral("لايفي"),
				 QStringLiteral("انضاف مشهد لايفي للمشهد الحالي فوق كل شي.\n"
						"إذا عدّلت المشهد بلايفي، كبس «حفظ» هونيك وبيتحدّث بالبث لحاله."));
}
