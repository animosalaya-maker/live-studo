#include "MainWindow.h"

#include "ChatPanel.h"
#include "ControlsPanel.h"
#include "MixerPanel.h"
#include "PreviewWidget.h"
#include "ScenesPanel.h"
#include "SettingsDialog.h"
#include "SourcesPanel.h"
#include "Theme.h"
#include "TransitionsPanel.h"
#include "LivelyWindow.h"
#include "platforms/PlatformRegistry.h"
#include "platforms/TikTok.h"
#include "app/CloudSync.h"
#include "app/Settings.h"
#include "obs/OutputManager.h"

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QFrame>
#include <QLabel>
#include <QPushButton>
#include <memory>
#include <QMenuBar>
#include <QMessageBox>
#include <QProcess>
#include <QShortcut>
#include "GripSplitter.h"
#include <QSplitter>
#include <QStackedWidget>
#include <QStatusBar>
#include <QTimer>
#include <algorithm>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>
#include <cstring>
#include <util/platform.h>

MainWindow::MainWindow()
{
	setWindowTitle("Livey Studio");
	setMinimumSize(1100, 700);

	auto *central = new QWidget();
	auto *root = new QVBoxLayout(central);
	root->setContentsMargins(12, 8, 12, 6);
	root->setSpacing(10);

	// previews
	m_previewArea = new QWidget();
	m_previewArea->setObjectName("previewCard");
	m_previewArea->setAttribute(Qt::WA_StyledBackground);
	auto *ph = new QHBoxLayout(m_previewArea);
	ph->setContentsMargins(14, 14, 14, 14);
	ph->setSpacing(14);
	m_wide = new PreviewWidget(Canvas::Wide);
	m_tall = new PreviewWidget(Canvas::Tall);
	// 16:9 on the left, 9:16 on the right, as in the design, whatever the UI direction
	m_previewArea->setLayoutDirection(Qt::LeftToRight);
	ph->addStretch(0);
	ph->addWidget(m_wide, 1);
	ph->addWidget(m_tall, 0);
	ph->addStretch(0);
	m_previewArea->installEventFilter(this);

	// studio layout (design 3), positions on screen whatever the UI direction:
	//   left: scenes over sources | middle: the preview | right: controls over platforms
	//   bottom: audio mixer, and transitions under the right column
	auto rtl = [](QWidget *w) {
		w->setLayoutDirection(Qt::RightToLeft);
		return w;
	};
	m_sources = new SourcesPanel();
	m_controls = new ControlsPanel();

	m_left = new GripSplitter(Qt::Vertical);
	m_left->addWidget(rtl(new ScenesPanel()));
	m_left->addWidget(rtl(m_sources));
	m_left->setChildrenCollapsible(false);

	m_right = new GripSplitter(Qt::Vertical);
	m_right->addWidget(rtl(m_controls));
	m_right->addWidget(rtl(buildRightTabs()));
	m_right->setChildrenCollapsible(false);

	m_main = new GripSplitter(Qt::Horizontal);
	m_main->setLayoutDirection(Qt::LeftToRight);
	m_main->addWidget(m_left);
	m_main->addWidget(m_previewArea);
	m_main->addWidget(m_right);
	m_main->setStretchFactor(0, 0);
	m_main->setStretchFactor(1, 1);
	m_main->setStretchFactor(2, 0);
	m_main->setChildrenCollapsible(false);
	m_left->setMinimumWidth(190);
	m_right->setMinimumWidth(180);
	m_previewArea->setMinimumWidth(320);

	m_panels = new GripSplitter(Qt::Horizontal);
	m_panels->setLayoutDirection(Qt::LeftToRight);
	m_panels->addWidget(rtl(new MixerPanel()));
	m_panels->addWidget(rtl(new TransitionsPanel()));
	m_panels->setStretchFactor(0, 1);
	m_panels->setStretchFactor(1, 0);
	m_panels->setChildrenCollapsible(false);
	m_panels->widget(0)->setMinimumWidth(200);
	m_panels->widget(1)->setMinimumWidth(150);

	m_vsplit = new GripSplitter(Qt::Vertical);
	m_vsplit->addWidget(m_main);
	m_vsplit->addWidget(m_panels);
	m_vsplit->setStretchFactor(0, 1);
	m_vsplit->setStretchFactor(1, 0);
	m_vsplit->setChildrenCollapsible(false);
	m_panels->setMinimumHeight(150);
	root->addWidget(m_vsplit, 1);
	setCentralWidget(central);

	// status bar
	m_destLabel = new QLabel();
	m_streamTime = new QLabel();
	m_recTime = new QLabel();
	m_stats = new QLabel();
	statusBar()->addWidget(m_destLabel, 1);
	statusBar()->addPermanentWidget(m_streamTime);
	statusBar()->addPermanentWidget(m_recTime);
	statusBar()->addPermanentWidget(m_stats);

	// top row: the menus, the 16:9 / 9:16 switch right after «مساعدة», and the name at the far end
	m_menu = new QMenuBar();
	m_menu->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Preferred);
	buildMenus();
	// outside the window's own menu slot QMenuBar only asks for room for its "»"
	// button, so give it the width of all its titles (again after a font change)
	auto fitMenu = [this]() {
		const QFontMetrics fm(m_menu->font());
		int w = 24;
		for (QAction *a : m_menu->actions())
			w += fm.horizontalAdvance(a->text()) + 40;
		m_menu->setFixedWidth(w);
	};
	fitMenu();
	connect(Theme::notifier(), &Theme::Notifier::changed, this, fitMenu);
	auto *top = new QWidget();
	auto *th = new QHBoxLayout(top);
	th->setContentsMargins(4, 6, 16, 2);
	th->setSpacing(10);
	QWidget *canvasBar = buildCanvasBar();
	th->addWidget(m_brand, 0, Qt::AlignVCenter); // the name first, at the far right
	th->addWidget(m_menu, 0, Qt::AlignVCenter);
	th->addWidget(canvasBar, 1);
	setMenuWidget(top);
	top->installEventFilter(this);

	// selection: preview <-> sources list
	for (PreviewWidget *p : {m_wide, m_tall}) {
		connect(p, &PreviewWidget::sourceSelected, this, &MainWindow::selectSource);
		connect(p, &PreviewWidget::contextMenuRequested, this, [this](obs_sceneitem_t *item, const QPoint &pos) {
			m_sources->showItemMenu(item ? obs_sceneitem_get_source(item) : nullptr, pos);
		});
	}
	connect(m_sources, &SourcesPanel::sourceSelected, this, &MainWindow::selectSource);
	// Delete key: deletes the selected source (asks first), unless typing in a box
	auto *del = new QShortcut(QKeySequence(Qt::Key_Delete), this);
	del->setContext(Qt::WindowShortcut);
	connect(del, &QShortcut::activated, this, [this]() {
		QWidget *f = QApplication::focusWidget();
		if (f && (f->inherits("QLineEdit") || f->inherits("QTextEdit") || f->inherits("QPlainTextEdit") ||
			  f->inherits("QAbstractSpinBox")))
			return;
		m_sources->removeSelected();
	});
	connect(&ObsCore::get(), &ObsCore::currentSceneChanged, this, [this]() { selectSource(nullptr); });
	connect(&ObsCore::get(), &ObsCore::canvasModeChanged, this, &MainWindow::applyCanvasMode);
	connect(m_controls, &ControlsPanel::settingsRequested, this, [this]() { openSettings(); });

	OutputManager &out = OutputManager::get();
	connect(&out, &OutputManager::message, this, &MainWindow::showMessage);
	connect(&out, &OutputManager::statsUpdated, this, &MainWindow::updateStatus);
	connect(&out, &OutputManager::destinationsChanged, this, &MainWindow::updateStatus);
	connect(&out, &OutputManager::streamingChanged, this, &MainWindow::updateStatus);
	connect(&out, &OutputManager::recordingChanged, this, &MainWindow::updateStatus);

	m_cpu = os_cpu_usage_info_start();
	auto *timer = new QTimer(this);
	connect(timer, &QTimer::timeout, this, [this]() {
		// sample CPU on this fixed 1 s tick only: the status line is also
		// refreshed by output events, and querying between ticks measures an
		// almost-empty interval and reads 0%
		m_cpuPercent = m_cpu ? os_cpu_usage_info_query(m_cpu) : 0.0;
		updateStatus();
	});
	timer->start(1000);

	// keep the scene collection safe even if the PC crashes
	auto *autosave = new QTimer(this);
	connect(autosave, &QTimer::timeout, this, []() { ObsCore::get().saveCollection(); });
	autosave->start(30000);
	// and soon after scenes or sources are added, removed or renamed (saved on the Livey account too)
	auto *soonSave = new QTimer(this);
	soonSave->setSingleShot(true);
	soonSave->setInterval(2000);
	connect(soonSave, &QTimer::timeout, this, []() { ObsCore::get().saveCollection(); });
	ObsCore &core = ObsCore::get();
	for (auto sig : {&ObsCore::scenesChanged, &ObsCore::sourcesChanged, &ObsCore::audioSourcesChanged})
		connect(&core, sig, soonSave, qOverload<>(&QTimer::start));

	setupHotkeys();
	applyCanvasMode(ObsCore::get().canvasMode());

	Settings &s = Settings::get();
	restoreGeometry(s.value("window/geometry").toByteArray());
	const bool restored = m_vsplit->restoreState(s.value("window/s3_vsplit").toByteArray());
	m_main->restoreState(s.value("window/s3_main").toByteArray());
	m_left->restoreState(s.value("window/s3_left").toByteArray());
	m_right->restoreState(s.value("window/s3_right").toByteArray());
	m_panels->restoreState(s.value("window/s3_bottom").toByteArray());
	if (!restored)
		QTimer::singleShot(0, this, &MainWindow::resetLayout);
	updateStatus();

	// scenes, backgrounds and Livey links saved on the account (livey.live)
	CloudSync &cloud = CloudSync::get();
	connect(&cloud, &CloudSync::message, this, [this](const QString &text, bool error) {
		if (error)
			showMessage(text, true);
		else
			statusBar()->showMessage(text, 6000);
	});
	connect(&cloud, &CloudSync::newerOnServer, this, [this]() {
		if (QMessageBox::question(this, QStringLiteral("مشاهدك المحفوظة"),
					  QStringLiteral("في نسخة أحدث من مشاهدك محفوظة على حسابك (من كمبيوتر تاني). "
							 "بدك ترجّعها هون؟ المشاهد اللي على هالكمبيوتر بتنحفظ نسخة احتياط.")) == QMessageBox::Yes)
			CloudSync::get().pull(QStringLiteral("رجّعنا أحدث نسخة من مشاهدك."));
	});
	connect(&cloud, &CloudSync::restartNeeded, this, [this](const QString &why) {
		if (OutputManager::get().streaming() || OutputManager::get().recording()) {
			QMessageBox::information(this, QStringLiteral("مشاهدك المحفوظة"),
						 why + QStringLiteral("\nبتظهر لما تسكّر التطبيق وترجع تفتحه بعد البث."));
			return;
		}
		QMessageBox::information(this, QStringLiteral("مشاهدك المحفوظة"),
					 why + QStringLiteral("\nالتطبيق رح يسكّر ويرجع يفتح لحاله هلق."));
		if (QProcess::startDetached(QApplication::applicationFilePath(), {"--after-restart"}))
			close();
	});
	QTimer::singleShot(1500, &cloud, [&cloud]() { cloud.start(); });

	// first run: sign in to Livey with Google (scenes saved on the account, back on any PC),
	// then link the streaming accounts. The Livey question is asked once, new users and old.
	const bool askLivey = !CloudSync::get().signedIn() && !s.flag("livey/asked", false);
	const bool welcome = !s.flag("app/welcomed", false);
	s.setValue("livey/asked", true);
	s.setValue("app/welcomed", true);
	if (askLivey || welcome)
		QTimer::singleShot(600, this, [this, askLivey, welcome]() {
			if (askLivey) {
				QMessageBox box(QMessageBox::Question, QStringLiteral("أهلاً بـ Livey Studio"),
						QStringLiteral("فوت بحساب جوجل تبعك (نفس حسابك على موقع لايفي)، "
							       "ومشاهدك وخلفياتك بتنحفظ عليه: بترجعلك على أي كمبيوتر بتفوت عليه، "
							       "وبتشوفها كمان على livey.live."),
						QMessageBox::NoButton, this);
				QPushButton *go = box.addButton(QStringLiteral("فوت بجوجل"), QMessageBox::AcceptRole);
				box.addButton(QStringLiteral("بعدين"), QMessageBox::RejectRole);
				box.setDefaultButton(go);
				box.exec();
				if (box.clickedButton() == go)
					CloudSync::get().signIn();
			}
			if (welcome &&
			    QMessageBox::question(this, QStringLiteral("أهلاً بـ Livey Studio"),
						  QStringLiteral("بدك تربط حساباتك (يوتيوب، فيسبوك، تويتش، تيك توك…) هلق؟ "
								 "بعد الربط بتضغط «ابدأ البث» وبيطلع البث على كلهن بنفس الوقت.")) ==
				    QMessageBox::Yes)
				openSettings(SettingsDialog::Accounts);
		});
}

MainWindow::~MainWindow()
{
	os_cpu_usage_info_destroy(m_cpu);
}

QWidget *MainWindow::buildCanvasBar()
{
	auto *bar = new QWidget();
	auto *h = new QHBoxLayout(bar);
	h->setContentsMargins(0, 0, 0, 0);

	h->setSpacing(10);
	auto *brand = new QLabel();
	brand->setObjectName("brand");
	auto paintBrand = [brand]() {
		// the Livey Studio mark: the app icon, then the name
		brand->setText(QStringLiteral("<img src=':/icons/app.png' width='26' height='26' style='vertical-align:middle'>"
					      "&nbsp;<span style='color:%1;font-weight:bold'>Livey</span> <span>Studio</span>")
				       .arg(Theme::current().accentText.name()));
	};
	paintBrand();
	connect(Theme::notifier(), &Theme::Notifier::changed, brand, paintBrand);
	brand->setLayoutDirection(Qt::LeftToRight);

	auto *seg = new QWidget();
	seg->setObjectName("segBar");
	seg->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed); // never squeezed
	seg->setAttribute(Qt::WA_StyledBackground);
	auto *sh = new QHBoxLayout(seg);
	sh->setContentsMargins(4, 4, 4, 4);
	sh->setSpacing(4);
	const QString labels[3] = {QStringLiteral("▭  عريض 16:9"), QStringLiteral("▯  طولي 9:16"), QStringLiteral("▭▯  الاثنين")};
	for (int i = 0; i < 3; i++) {
		auto *b = new QToolButton();
		b->setObjectName("seg");
		b->setText(labels[i]);
		b->setCheckable(true);
		b->setAutoExclusive(true);
		connect(b, &QToolButton::clicked, this, [i]() { ObsCore::get().setCanvasMode(CanvasMode(i)); });
		sh->addWidget(b);
		m_modeButtons[i] = b;
	}
	h->addWidget(seg, 0, Qt::AlignVCenter);
	h->addStretch(1);
	// «لايفي» in the middle of the window: a spacer on its far side is sized so it
	// is centred when there is room, and the layout keeps it clear of everything
	m_lively = buildLivelyBar(bar);
	h->addWidget(m_lively, 0, Qt::AlignVCenter);
	m_livelySpacer = new QWidget();
	m_livelySpacer->setFixedWidth(0);
	h->addWidget(m_livelySpacer);

	m_liveBadge = new QLabel();
	h->addWidget(m_liveBadge, 0, Qt::AlignVCenter);
	m_brand = brand;
	return bar;
}

void MainWindow::applyCanvasMode(CanvasMode m)
{
	m_modeButtons[int(m)]->setChecked(true);
	m_wide->setVisible(m != CanvasMode::Tall);
	m_tall->setVisible(m != CanvasMode::Wide);
	auto *layout = static_cast<QHBoxLayout *>(m_previewArea->layout());
	// [stretch][wide][tall][stretch]: the outer stretches centre the pair in dual mode
	const bool dual = m == CanvasMode::Dual;
	layout->setStretch(0, dual ? 1 : 0);
	layout->setStretch(1, dual ? 0 : 1);
	layout->setStretch(2, dual ? 0 : 1);
	layout->setStretch(3, dual ? 1 : 0);
	fitTallPreview();
}

// In dual mode the 9:16 preview gets exactly the width its picture needs,
// so the two pictures sit side by side instead of across a wide gap.
void MainWindow::fitTallPreview()
{
	if (ObsCore::get().canvasMode() != CanvasMode::Dual) {
		for (QWidget *w : {static_cast<QWidget *>(m_wide), static_cast<QWidget *>(m_tall)}) {
			w->setMinimumWidth(0);
			w->setMaximumWidth(QWIDGETSIZE_MAX);
		}
		return;
	}
	const QMargins mg = m_previewArea->layout()->contentsMargins();
	const int h = m_previewArea->height() - mg.top() - mg.bottom();
	const int availW = m_previewArea->width() - mg.left() - mg.right() - m_previewArea->layout()->spacing();
	const int tallW = std::max(80, h * 9 / 16 + 8);
	const int wideW = std::max(160, std::min(h * 16 / 9 + 8, availW - tallW));
	m_tall->setFixedWidth(tallW);
	m_wide->setFixedWidth(wideW);
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == m_previewArea && event->type() == QEvent::Resize)
		fitTallPreview();
	if (m_lively && watched == menuWidget() && event->type() == QEvent::Resize)
		placeLivelyBar();
	return QMainWindow::eventFilter(watched, event);
}

// Default sizes: the preview takes what the side columns and the mixer leave.
void MainWindow::resetLayout()
{
	const int h = m_vsplit->height();
	const int bottom = std::max(170, h * 27 / 100);
	m_vsplit->setSizes({h - bottom, bottom});
	const int w = m_main->width();
	const int side = 250, right = 260;
	m_main->setSizes({side, w - side - right, right});
	m_panels->setSizes({m_panels->width() - right, right});
	const int lh = m_left->height();
	m_left->setSizes({lh / 2, lh - lh / 2});
	const int rh = m_right->height();
	m_right->setSizes({rh * 40 / 100, rh - rh * 40 / 100});
}

// «المنصات | التعليقات»: two tabs under the controls. The comments come
// forward by themselves when a stream starts that can show them.
QWidget *MainWindow::buildRightTabs()
{
	auto *box = new QWidget();
	auto *v = new QVBoxLayout(box);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(6);
	auto *seg = new QWidget();
	seg->setObjectName("segBar");
	seg->setAttribute(Qt::WA_StyledBackground);
	auto *sh = new QHBoxLayout(seg);
	sh->setContentsMargins(4, 4, 4, 4);
	sh->setSpacing(4);
	auto *platformsTab = new QToolButton();
	auto *chatTab = new QToolButton();
	for (QToolButton *b : {platformsTab, chatTab}) {
		b->setObjectName("seg");
		b->setCheckable(true);
		b->setAutoExclusive(true);
		b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		sh->addWidget(b);
	}
	platformsTab->setText(QStringLiteral("المنصات"));
	chatTab->setText(QStringLiteral("التعليقات"));
	v->addWidget(seg);

	auto *stack = new QStackedWidget();
	QWidget *platforms = buildPlatformsPanel();
	m_chat = new ChatPanel();
	stack->addWidget(platforms);
	stack->addWidget(m_chat);
	v->addWidget(stack, 1);

	auto showChat = [this, stack, chatTab, platformsTab]() {
		if (m_chat->isWindow()) { // popped out: bring its window up, the column keeps the platforms
			platformsTab->setChecked(true);
			m_chat->raise();
			m_chat->activateWindow();
		} else {
			chatTab->setChecked(true);
			stack->setCurrentWidget(m_chat);
		}
	};
	const bool chatFirst = Settings::get().text("view/right_tab") == "chat";
	(chatFirst ? chatTab : platformsTab)->setChecked(true);
	stack->setCurrentWidget(chatFirst ? m_chat : platforms);
	connect(platformsTab, &QToolButton::clicked, this, [stack, platforms]() {
		stack->setCurrentWidget(platforms);
		Settings::get().setValue("view/right_tab", "platforms");
	});
	connect(chatTab, &QToolButton::clicked, this, [showChat]() {
		showChat();
		Settings::get().setValue("view/right_tab", "chat");
	});
	connect(m_chat, &ChatPanel::docked, this, [stack, chatTab, this]() {
		stack->setCurrentWidget(m_chat);
		chatTab->setChecked(true);
	});
	connect(m_chat, &ChatPanel::poppedOut, this, [stack, platforms, platformsTab]() {
		stack->setCurrentWidget(platforms);
		platformsTab->setChecked(true);
	});
	connect(m_chat, &ChatPanel::unreadChanged, chatTab, [chatTab](int n) {
		chatTab->setText(n > 0 ? QStringLiteral("التعليقات (%1)").arg(n > 99 ? QStringLiteral("99+") : QString::number(n))
				       : QStringLiteral("التعليقات"));
	});
	connect(&OutputManager::get(), &OutputManager::streamingChanged, this, [this, showChat](bool on) {
		if (!on || m_chat->isWindow())
			return;
		for (Platform *p : PlatformRegistry::get().active())
			if (p->chatCaps() & ChatRead) {
				showChat();
				return;
			}
	});
	return box;
}

// «المنصات»: every destination and whether the next stream goes there.
QWidget *MainWindow::buildPlatformsPanel()
{
	auto *panel = new QFrame();
	panel->setObjectName("panel");
	auto *v = new QVBoxLayout(panel);
	v->setContentsMargins(10, 8, 10, 8);
	v->setSpacing(5);
	auto *rows = new QVBoxLayout();
	rows->setSpacing(4);
	v->addLayout(rows);
	v->addStretch();
	auto *link = new QPushButton(QStringLiteral("ربط حساب…"));
	v->addWidget(link);
	connect(link, &QPushButton::clicked, this, [this]() { openSettings(SettingsDialog::Accounts); });

	// the Livey account the scenes are saved on (any platform, or none)
	auto *livey = new QPushButton();
	auto showLivey = [livey]() {
		CloudSync &c = CloudSync::get();
		livey->setText(c.signedIn()    ? QStringLiteral("✓ مشاهدك محفوظة بلايفي")
			       : c.signingIn() ? QStringLiteral("عم نستنى موافقتك…")
					       : QStringLiteral("احفظ مشاهدك بلايفي"));
		livey->setToolTip(c.signedIn() ? QStringLiteral("حساب لايفي: %1\nكبس لتشوف مشاهدك على موقع لايفي").arg(c.accountName())
					       : QStringLiteral("فوت على لايفي بحساب جوجل (مرة وحدة)، ومشاهدك وخلفياتك بترجعلك على أي كمبيوتر"));
	};
	showLivey();
	v->addWidget(livey);
	connect(&CloudSync::get(), &CloudSync::accountChanged, livey, showLivey);
	connect(livey, &QPushButton::clicked, this, [this]() {
		if (CloudSync::get().signedIn())
			LivelyWindow::openPath(QStringLiteral("/scenes"), this);
		else
			CloudSync::get().signIn();
	});

	struct Row {
		Platform *p;
		QLabel *state;
	};
	auto list = std::make_shared<QList<Row>>();
	for (Platform *p : PlatformRegistry::get().all()) {
		auto *h = new QHBoxLayout();
		auto *name = new QLabel(p->name());
		auto *state = new QLabel();
		state->setObjectName("platformState");
		h->addWidget(name, 1);
		h->addWidget(state);
		rows->addLayout(h);
		list->append({p, state});
	}
	auto refresh = [list]() {
		for (const Row &r : *list) {
			const bool linked = r.p->isLinked();
			const bool on = linked && r.p->enabled();
			r.state->setText(on ? QStringLiteral("جاهز") : linked ? QStringLiteral("موقّف") : QStringLiteral("غير مربوط"));
			const QColor c = on ? Theme::current().accentText : Theme::current().muted;
			r.state->setStyleSheet(QStringLiteral("color:%1;font-size:11px;").arg(c.name()));
		}
	};
	refresh();
	for (const Row &r : *list)
		connect(r.p, &Platform::linkChanged, panel, refresh);
	connect(&OutputManager::get(), &OutputManager::destinationsChanged, panel, refresh);
	connect(Theme::notifier(), &Theme::Notifier::changed, panel, refresh);
	return panel;
}

// «لايفي»: the Lively site (scenes / packages, alerts), opened inside the app.
QWidget *MainWindow::buildLivelyBar(QWidget *parent)
{
	auto *bar = new QWidget(parent);
	bar->setObjectName("segBar");
	bar->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
	bar->setAttribute(Qt::WA_StyledBackground);
	auto *h = new QHBoxLayout(bar);
	h->setContentsMargins(4, 4, 4, 4);
	h->setSpacing(4);
	auto *tag = new QLabel(QStringLiteral("لايفي"));
	tag->setObjectName("livelyTag");
	h->addWidget(tag);
	m_livelyTag = tag;
	auto *edit = new QToolButton();
	edit->setObjectName("seg");
	edit->setText(QStringLiteral("عدّل مشهدي"));
	edit->setToolTip(QStringLiteral("بيفتح محرّر مشهد لايفي جوّا البرنامج"));
	connect(edit, &QToolButton::clicked, this, [this]() { LivelyWindow::openEditor(this, false); });
	h->addWidget(edit);
	auto *add = new QToolButton();
	add->setObjectName("seg");
	add->setText(QStringLiteral("أضف للبث"));
	add->setToolTip(QStringLiteral("بيحط مشهدك اللي عملته بلايفي بالمشهد الحالي، فوق كل شي"));
	connect(add, &QToolButton::clicked, this, [this]() { LivelyWindow::openEditor(this, true); });
	h->addWidget(add);
	auto *packs = new QToolButton();
	packs->setObjectName("seg");
	packs->setText(QStringLiteral("الباكجات"));
	packs->setToolTip(QStringLiteral("افتح موقع لايفي جوّا التطبيق"));
	connect(packs, &QToolButton::clicked, this, [this]() { LivelyWindow::open(LivelyWindow::Packages, this); });
	h->addWidget(packs);
	m_livelyPacks = packs;
	return bar;
}

void MainWindow::placeLivelyBar()
{
	QWidget *top = menuWidget();
	// narrow window: drop the «لايفي» word first, so the 16:9 / 9:16 switch never gets squeezed
	m_livelyTag->setVisible(top->width() >= 1280);
	m_livelyPacks->setVisible(top->width() >= 1180); // the packages also open from the site itself
	m_brand->setVisible(top->width() >= 1200); // then the app name, at the smallest sizes
	// physical left edge of the bar if it were centred, minus what is already left of it
	const int want = (top->width() - m_lively->width()) / 2;
	const int badge = m_liveBadge->isVisibleTo(top) ? m_liveBadge->sizeHint().width() + 10 : 0;
	const int fixed = 4 /* row margin */ + badge;
	// never push into the 16:9 / 9:16 switch (anchored on the right), so the row never grows
	const QWidget *seg = m_modeButtons[0]->parentWidget();
	const int room = seg->mapTo(top, QPoint(0, 0)).x() - 14 - m_lively->width() - fixed;
	const int sp = std::max(0, std::min(want - fixed, room));
	if (m_livelySpacer->width() != sp)
		m_livelySpacer->setFixedWidth(sp);
}

void MainWindow::buildMenus()
{
	QMenu *file = m_menu->addMenu(QStringLiteral("ملف"));
	file->addAction(QStringLiteral("فتح مجلد التسجيلات"), this, []() {
		const QString dir = Settings::get().text("record/path", Settings::defaultRecordingDir());
		QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
	});
	file->addAction(QStringLiteral("الإعدادات…"), this, [this]() { openSettings(); });
	file->addSeparator();
	file->addAction(QStringLiteral("خروج"), this, &QWidget::close);

	QMenu *view = m_menu->addMenu(QStringLiteral("عرض"));
	view->addAction(QStringLiteral("الشاشة العريضة"), this, []() { ObsCore::get().setCanvasMode(CanvasMode::Wide); });
	view->addAction(QStringLiteral("الشاشة الطولية"), this, []() { ObsCore::get().setCanvasMode(CanvasMode::Tall); });
	view->addAction(QStringLiteral("الشاشتين مع بعض"), this, []() { ObsCore::get().setCanvasMode(CanvasMode::Dual); });
	view->addSeparator();
	view->addAction(QStringLiteral("إرجاع ترتيب الواجهة الافتراضي"), this, &MainWindow::resetLayout);

	QMenu *accounts = m_menu->addMenu(QStringLiteral("الحسابات"));
	accounts->addAction(QStringLiteral("ربط المنصات…"), this, [this]() { openSettings(SettingsDialog::Accounts); });
	accounts->addAction(QStringLiteral("عنوان ووصف البث…"), this, [this]() { openSettings(SettingsDialog::Stream); });
	accounts->addSeparator();
	// the Livey account: scenes, backgrounds and Livey links are saved on it
	QAction *livey = accounts->addAction(QString());
	auto showLivey = [livey]() {
		CloudSync &c = CloudSync::get();
		livey->setText(c.signedIn()    ? QStringLiteral("اطلع من حساب لايفي (%1)").arg(c.accountName())
			       : c.signingIn() ? QStringLiteral("عم نستنى الموافقة بالمتصفح… (كبس لتفتحها من جديد)")
					       : QStringLiteral("سجّل دخول بلايفي بحساب جوجل (لحفظ مشاهدك)…"));
	};
	showLivey();
	connect(&CloudSync::get(), &CloudSync::accountChanged, this, showLivey);
	connect(livey, &QAction::triggered, this, [this]() {
		CloudSync &c = CloudSync::get();
		if (!c.signedIn()) {
			c.signIn();
			return;
		}
		if (QMessageBox::question(this, QStringLiteral("حساب لايفي"),
					  QStringLiteral("بدك تطلع من حساب لايفي «%1»؟ مشاهدك بتضل هون وعلى حسابك، "
							 "بس التعديلات الجديدة ما بتنحفظ عليه لحتى ترجع تفوت.")
						  .arg(c.accountName())) == QMessageBox::Yes)
			c.signOut();
	});
	auto needAccount = [this](const QString &title) {
		if (CloudSync::get().signedIn())
			return true;
		if (QMessageBox::question(this, title,
					  QStringLiteral("مشاهدك بتنحفظ على حساب لايفي تبعك (نفس حسابك على livey.live)، "
							 "وبترجعلك على أي كمبيوتر بتفوت عليه بنفس الحساب. بدك تسجّل دخول هلق؟")) ==
		    QMessageBox::Yes)
			CloudSync::get().signIn();
		return false;
	};
	accounts->addAction(QStringLiteral("احفظ مشاهدي على حسابي هلق"), this, [needAccount]() {
		if (!needAccount(QStringLiteral("حفظ المشاهد")))
			return;
		ObsCore::get().saveCollection(); // the upload follows a few seconds after
		CloudSync::get().pushNow();
	});
	accounts->addAction(QStringLiteral("رجّع مشاهدي المحفوظة على حسابي…"), this, [this, needAccount]() {
		if (!needAccount(QStringLiteral("مشاهدي المحفوظة")))
			return;
		if (QMessageBox::question(this, QStringLiteral("مشاهدي المحفوظة"),
					  QStringLiteral("بدك ترجّع المشاهد المحفوظة على حسابك مكان اللي هون؟ "
							 "اللي هون بينحفظ نسخة احتياط.")) == QMessageBox::Yes)
			CloudSync::get().pull(QStringLiteral("رجّعنا مشاهدك المحفوظة."));
	});
	accounts->addAction(QStringLiteral("شوف مشاهدي على موقع لايفي"), this, [this]() {
		LivelyWindow::openPath(QStringLiteral("/scenes"), this);
	});

	QMenu *tools = m_menu->addMenu(QStringLiteral("أدوات"));
	tools->addAction(QStringLiteral("الكاميرا الافتراضية"), this, [this]() {
		OutputManager &out = OutputManager::get();
		QString err;
		if (out.virtualCamActive())
			out.stopVirtualCam();
		else if (!out.startVirtualCam(err))
			showMessage(err, true);
	});
	tools->addAction(QStringLiteral("الاختصارات…"), this, [this]() { openSettings(SettingsDialog::Hotkeys); });
	// the hidden page the TikTok comments are read from, e.g. when TikTok asks for a check
	tools->addAction(QStringLiteral("صفحة تعليقات تيك توك"), this, []() {
		if (auto *tt = qobject_cast<TikTok *>(PlatformRegistry::get().byId("tiktok")))
			tt->showChatPage();
	});

	QMenu *help = m_menu->addMenu(QStringLiteral("مساعدة"));
	help->addAction(QStringLiteral("حول Livey Studio"), this, [this]() {
		QMessageBox::about(this, "Livey Studio",
				   QStringLiteral("<h3>Livey Studio %1</h3><p>بث مباشر على كل المنصات بنفس الوقت، بشاشة عريضة وطولية.</p>"
						  "<p>مبني على libobs (OBS Studio) — رخصة GPL-2.0.</p>")
					   .arg(LS_VERSION));
	});
}

void MainWindow::openSettings(int page)
{
	SettingsDialog dlg(this);
	dlg.showPage(SettingsDialog::Page(page));
	connect(&dlg, &SettingsDialog::hotkeysChanged, this, &MainWindow::setupHotkeys);
	bool quit = false;
	connect(&dlg, &SettingsDialog::exitRequested, this, [&quit]() { quit = true; });
	dlg.exec();
	updateStatus();
	if (quit)
		QTimer::singleShot(0, this, &QWidget::close); // asks first if a stream or recording is running
}

void MainWindow::selectSource(obs_source_t *src)
{
	m_wide->setSelectedSource(src);
	m_tall->setSelectedSource(src);
	if (m_sources->selectedSource() != src)
		m_sources->setSelectedSource(src);
}

void MainWindow::setupHotkeys()
{
	qDeleteAll(m_shortcuts);
	m_shortcuts.clear();
	Settings &s = Settings::get();
	auto add = [this, &s](const QString &key, const QString &def, std::function<void()> fn) {
		const QKeySequence seq(s.text("hotkeys/" + key, def));
		if (seq.isEmpty())
			return;
		auto *sc = new QShortcut(seq, this);
		sc->setContext(Qt::ApplicationShortcut);
		connect(sc, &QShortcut::activated, this, fn);
		m_shortcuts.append(sc);
	};
	add("stream", "Ctrl+Shift+S", [this]() { m_controls->toggleStreaming(); });
	add("record", "Ctrl+Shift+R", [this]() { m_controls->toggleRecording(); });
	add("replay", "Ctrl+Shift+P", []() { OutputManager::get().saveReplay(); });
	add("mute_mic", "Ctrl+Shift+M", []() {
		for (obs_source_t *src : ObsCore::get().globalAudio())
			if (strcmp(obs_source_get_id(src), ObsCore::micAudioId()) == 0)
				obs_source_set_muted(src, !obs_source_muted(src));
	});
	add("canvas", "", []() {
		ObsCore &core = ObsCore::get();
		core.setCanvasMode(core.canvasMode() == CanvasMode::Wide ? CanvasMode::Tall : CanvasMode::Wide);
	});
}

static QString clock(qint64 secs)
{
	return QStringLiteral("%1:%2:%3")
		.arg(secs / 3600, 2, 10, QChar('0'))
		.arg((secs / 60) % 60, 2, 10, QChar('0'))
		.arg(secs % 60, 2, 10, QChar('0'));
}

void MainWindow::updateStatus()
{
	OutputManager &out = OutputManager::get();

	QStringList chips, compact, details;
	double kbps = 0;
	int dropped = 0, total = 0;
	for (const OutputManager::DestStatus &d : out.destinations()) {
		QString color = Theme::current().muted.name(), state = QStringLiteral("جاهز");
		switch (d.state) {
		case OutputManager::DestState::Preparing:
		case OutputManager::DestState::Connecting:
			color = Theme::current().accent.name();
			state = QStringLiteral("عم يتصل");
			break;
		case OutputManager::DestState::Live:
			color = Theme::ok.name();
			state = QStringLiteral("مباشر");
			break;
		case OutputManager::DestState::Reconnecting:
			color = Theme::warn.name();
			state = QStringLiteral("إعادة اتصال");
			break;
		case OutputManager::DestState::Failed:
			color = Theme::live.name();
			state = QStringLiteral("فشل");
			break;
		default:
			break;
		}
		const QString shape = d.canvas == Canvas::Tall ? "9:16" : "16:9";
		chips << QStringLiteral("<span style='color:%1'>●</span> %2 <span style='color:%5'>(%3 · %4)</span>")
				 .arg(color, d.name, shape, state, Theme::current().disabled.name());
		// many platforms at once: name + coloured dot only (the full line is in the tooltip)
		compact << QStringLiteral("<span style='color:%1'>●</span> %2").arg(color, d.name);
		details << QStringLiteral("%1: %2 · %3").arg(d.name, shape, state);
		kbps += d.kbps;
		dropped += d.droppedFrames;
		total += d.totalFrames;
	}
	m_destLabel->setText(chips.isEmpty()     ? QStringLiteral("ما في منصات مفعّلة — الحسابات ← ربط المنصات")
			     : chips.size() > 2 ? compact.join("   ")
						: chips.join("   "));
	m_destLabel->setToolTip(details.join("\n"));

	const bool live = out.streaming();
	m_liveBadge->setText(live ? QStringLiteral("<span style='background:#ff3b3b;color:white;padding:3px 10px;border-radius:4px;"
						   "font-weight:bold'>● مباشر</span>")
				  : QString());
	m_streamTime->setText(live ? QStringLiteral("البث %1").arg(clock(out.streamSeconds())) : QString());
	m_recTime->setText(out.recording() ? QStringLiteral("<span style='color:#ff3b3b'>⏺</span> %1").arg(clock(out.recordSeconds()))
					   : QString());

	QStringList stats;
	if (live) {
		stats << QStringLiteral("%1 kb/s").arg(int(kbps));
		// no brackets: mixed Arabic/number runs inside parentheses get
		// reordered by the bidi algorithm and read wrong
		stats << QStringLiteral("إطارات ضايعة: %1").arg(dropped);
		if (dropped > 0 && total > 0)
			stats << QStringLiteral("نسبة الضياع %1%").arg(100.0 * dropped / total, 0, 'f', 1);
	}
	stats << QStringLiteral("CPU %1%").arg(m_cpuPercent, 0, 'f', 1);
	stats << QStringLiteral("%1 FPS").arg(obs_get_active_fps(), 0, 'f', 0);
	m_stats->setText(stats.join("  ·  "));
}

void MainWindow::showMessage(const QString &text, bool error)
{
	statusBar()->showMessage(text, error ? 15000 : 6000);
	if (error && !OutputManager::get().streaming())
		QMessageBox::warning(this, "Livey Studio", text);
}

void MainWindow::handleCommands(const QStringList &args)
{
	OutputManager &out = OutputManager::get();
	if (args.contains("--record") && !out.recording()) {
		// give cameras and capture sources a moment to start
		QTimer::singleShot(1200, this, [this]() {
			QString err;
			if (!OutputManager::get().startRecording(err))
				showMessage(err, true);
		});
	}
	if (args.contains("--settings"))
		QTimer::singleShot(300, this, [this]() { openSettings(SettingsDialog::Accounts); });
	if (args.contains("--stream") && !out.streaming())
		QTimer::singleShot(1200, this, []() { OutputManager::get().startStreaming(); });
	if (isMinimized())
		showNormal();
	raise();
	activateWindow();
}

void MainWindow::closeEvent(QCloseEvent *e)
{
	OutputManager &out = OutputManager::get();
	if (out.streaming() || out.recording()) {
		if (QMessageBox::question(this, QStringLiteral("خروج"),
					  QStringLiteral("في بث أو تسجيل شغّال. أكيد بدك تسكّر وتوقفهن؟")) != QMessageBox::Yes) {
			e->ignore();
			return;
		}
	}
	Settings &s = Settings::get();
	s.setValue("window/geometry", saveGeometry());
	s.setValue("window/s3_vsplit", m_vsplit->saveState());
	s.setValue("window/s3_main", m_main->saveState());
	s.setValue("window/s3_left", m_left->saveState());
	m_chat->dockBack();
	s.setValue("window/s3_right", m_right->saveState());
	s.setValue("window/s3_bottom", m_panels->saveState());
	s.sync();
	out.shutdown();
	ObsCore::get().saveCollection();
	e->accept();
}
