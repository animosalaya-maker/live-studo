#include "SettingsDialog.h"

#include "Theme.h"
#include "UiSounds.h"
#include "app/Settings.h"
#include "obs/ObsCore.h"
#include "obs/OutputManager.h"
#include "platforms/Facebook.h"
#include "platforms/KeyPlatform.h"
#include "platforms/PlatformRegistry.h"

#include <QPainter>
#include <QPixmap>
#include <QCheckBox>
#include <QClipboard>
#include <QGuiApplication>
#include <QSlider>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QStyle>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QUrl>
#include <QVBoxLayout>

static QLabel *hint(const QString &text)
{
	auto *l = new QLabel(text);
	l->setObjectName("hint");
	l->setWordWrap(true);
	return l;
}

static QWidget *scrollPage(QWidget *content)
{
	auto *scroll = new QScrollArea();
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->viewport()->setAutoFillBackground(false);
	content->setAutoFillBackground(false);
	scroll->setWidget(content);
	return scroll;
}

static QComboBox *combo(const QList<QPair<QString, QVariant>> &items, const QVariant &current)
{
	auto *c = new QComboBox();
	for (const auto &it : items)
		c->addItem(it.first, it.second);
	const int i = c->findData(current);
	c->setCurrentIndex(i >= 0 ? i : 0);
	return c;
}

static QComboBox *sizeCombo(const QStringList &sizes, const QString &current)
{
	auto *c = new QComboBox();
	c->setEditable(true);
	c->addItems(sizes);
	c->setCurrentText(current);
	c->lineEdit()->setLayoutDirection(Qt::LeftToRight);
	return c;
}

static QSpinBox *spin(int min, int max, int value, const QString &suffix = {})
{
	auto *s = new QSpinBox();
	s->setRange(min, max);
	s->setValue(value);
	s->setSuffix(suffix);
	return s;
}

SettingsDialog::SettingsDialog(QWidget *parent) : QDialog(parent)
{
	setWindowTitle(QStringLiteral("الإعدادات"));
	resize(1040, 720);

	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(16, 16, 16, 14);
	layout->setSpacing(14);
	auto *body = new QHBoxLayout();
	body->setSpacing(14);
	m_nav = new QListWidget();
	m_nav->setObjectName("settingsNav");
	m_nav->setFixedWidth(210);
	m_pages = new QStackedWidget();
	m_pages->setObjectName("settingsPage");
	m_pages->setAttribute(Qt::WA_StyledBackground);
	body->addWidget(m_nav);
	body->addWidget(m_pages, 1);
	layout->addLayout(body, 1);

	addPage(QStringLiteral("عام"), pageGeneral());
	addPage(QStringLiteral("الحسابات والمنصات"), pageAccounts());
	addPage(QStringLiteral("البث"), pageStream());
	addPage(QStringLiteral("المخرجات"), pageOutput());
	addPage(QStringLiteral("التسجيل"), pageRecording());
	addPage(QStringLiteral("الصوت"), pageAudio());
	addPage(QStringLiteral("الفيديو"), pageVideo());
	addPage(QStringLiteral("الاختصارات"), pageHotkeys());
	addPage(QStringLiteral("متقدم"), pageAdvanced());
	connect(m_nav, &QListWidget::currentRowChanged, m_pages, &QStackedWidget::setCurrentIndex);
	m_nav->setCurrentRow(0);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
	buttons->button(QDialogButtonBox::Save)->setText(QStringLiteral("حفظ"));
	buttons->button(QDialogButtonBox::Save)->setObjectName("primary");
	buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("إلغاء"));
	connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
		save();
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	// leaving the app: here, away from the studio buttons, so it is never clicked by mistake
	// (at the far side of the row, apart from «حفظ» and «إلغاء»)
	auto *exit = new QPushButton(QStringLiteral("خروج من البرنامج"));
	exit->setObjectName("danger");
	exit->setAutoDefault(false);
	connect(exit, &QPushButton::clicked, this, [this]() {
		emit exitRequested();
		reject();
	});
	auto *bottom = new QHBoxLayout();
	bottom->addWidget(exit);
	bottom->addStretch(1);
	bottom->addWidget(buttons);
	layout->addLayout(bottom);
}

void SettingsDialog::addPage(const QString &name, QWidget *page)
{
	m_nav->addItem(name);

	// every page: a clear heading, then roomy, aligned rows
	for (QFormLayout *form : page->findChildren<QFormLayout *>()) {
		form->setVerticalSpacing(14);
		form->setHorizontalSpacing(20);
		form->setLabelAlignment(Qt::AlignLeading | Qt::AlignVCenter);
		form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		if (form->parentWidget() && form->parentWidget()->parentWidget() &&
		    qobject_cast<QScrollArea *>(form->parentWidget()->parentWidget()->parentWidget()))
			form->setContentsMargins(4, 0, 4, 8);
	}
	auto *wrap = new QWidget();
	auto *v = new QVBoxLayout(wrap);
	v->setContentsMargins(22, 18, 22, 12);
	v->setSpacing(14);
	auto *title = new QLabel(name);
	title->setObjectName("pageTitle");
	v->addWidget(title);
	auto *line = new QFrame();
	line->setFixedHeight(1);
	line->setObjectName("pageLine");
	v->addWidget(line);
	v->addWidget(page, 1);
	m_pages->addWidget(wrap);
}

void SettingsDialog::showPage(Page p)
{
	m_nav->setCurrentRow(int(p));
}

// ---------------------------------------------------------------- pages

QWidget *SettingsDialog::pageGeneral()
{
	Settings &s = Settings::get();
	auto *w = new QWidget();
	auto *form = new QFormLayout(w);
	m_language = combo({{QStringLiteral("العربية"), "ar-SA"}, {"English", "en-US"}}, s.text("app/language", "ar-SA"));
	form->addRow(QStringLiteral("لغة أسماء المصادر والفلاتر"), m_language);

	// Look of the whole app, previewed live; Cancel puts the old one back.
	m_originalTheme = Theme::current().id;
	m_theme = new QComboBox();
	for (const Theme::Palette &t : Theme::themes()) {
		QPixmap swatch(28, 16);
		swatch.fill(Qt::transparent);
		QPainter sp(&swatch);
		sp.setRenderHint(QPainter::Antialiasing);
		sp.setPen(QPen(t.cardBorder, 1));
		sp.setBrush(t.card);
		sp.drawRoundedRect(QRectF(0.5, 0.5, 27, 15), 5, 5);
		sp.setPen(Qt::NoPen);
		sp.setBrush(t.accent);
		sp.drawEllipse(QRectF(16, 4, 8, 8));
		sp.end();
		m_theme->addItem(QIcon(swatch), t.name, t.id);
	}
	m_theme->setIconSize(QSize(28, 16));
	m_theme->setCurrentIndex(std::max(0, m_theme->findData(m_originalTheme)));
	connect(m_theme, qOverload<int>(&QComboBox::activated), this,
		[this]() { Theme::setTheme(m_theme->currentData().toString()); });
	form->addRow(QStringLiteral("التصميم"), m_theme);

	// Interface font, previewed live; Cancel puts the old one back.
	m_originalFont = s.text("app/font", Theme::defaultFont());
	m_font = new QComboBox();
	for (const auto &f : Theme::fonts()) {
		m_font->addItem(f.second, f.first);
		m_font->setItemData(m_font->count() - 1, QFont(f.first, 11), Qt::FontRole);
	}
	m_font->setCurrentIndex(std::max(0, m_font->findData(m_originalFont)));
	connect(m_font, qOverload<int>(&QComboBox::activated), this,
		[this]() { Theme::applyFont(m_font->currentData().toString()); });
	form->addRow(QStringLiteral("خط الواجهة"), m_font);
	m_confirmStart = new QCheckBox(QStringLiteral("اسألني قبل ما يبلّش البث"));
	m_confirmStart->setChecked(s.flag("app/confirm_start", false));
	m_confirmStop = new QCheckBox(QStringLiteral("اسألني قبل ما يوقف البث"));
	m_confirmStop->setChecked(s.flag("app/confirm_stop", true));
	m_recordWithStream = new QCheckBox(QStringLiteral("سجّل تلقائياً كل ما بلّشت بث"));
	m_recordWithStream->setChecked(s.flag("app/record_with_stream", false));
	form->addRow(m_confirmStart);
	form->addRow(m_confirmStop);
	form->addRow(m_recordWithStream);

	// Hover sounds (same styles as Dismo); every change plays a preview.
	m_hoverSounds = new QCheckBox(QStringLiteral("صوت خفيف لما يمرق الماوس على الأزرار"));
	m_hoverSounds->setChecked(s.flag("app/hover_sounds", true));
	m_hoverStyle = new QComboBox();
	for (const auto &st : UiSounds::styles())
		m_hoverStyle->addItem(st.second, st.first);
	m_hoverStyle->setCurrentIndex(
		std::max(0, m_hoverStyle->findData(s.integer("app/hover_sound", UiSounds::defaultStyle()))));
	m_hoverVolume = new QSlider(Qt::Horizontal);
	m_hoverVolume->setLayoutDirection(Qt::LeftToRight); // Qt fills the wrong side of a right-to-left slider
	m_hoverVolume->setRange(0, 100);
	m_hoverVolume->setValue(s.integer("app/hover_volume", 35));
	auto previewTick = [this]() { UiSounds::preview(m_hoverStyle->currentData().toInt(), m_hoverVolume->value()); };
	connect(m_hoverStyle, qOverload<int>(&QComboBox::activated), this, previewTick);
	connect(m_hoverVolume, &QSlider::sliderReleased, this, previewTick);
	auto syncHover = [this]() {
		m_hoverStyle->setEnabled(m_hoverSounds->isChecked());
		m_hoverVolume->setEnabled(m_hoverSounds->isChecked());
	};
	connect(m_hoverSounds, &QCheckBox::toggled, this, syncHover);
	syncHover();
	form->addRow(m_hoverSounds);
	form->addRow(QStringLiteral("نوع الصوت"), m_hoverStyle);
	form->addRow(QStringLiteral("علوّ الصوت"), m_hoverVolume);
	form->addRow(hint(QStringLiteral("تغيير اللغة بيتطبّق بعد إعادة تشغيل البرنامج.")));
	return scrollPage(w);
}

QWidget *SettingsDialog::accountRow(Platform *p)
{
	auto *row = new QFrame();
	row->setObjectName("accountRow");
	auto *h = new QHBoxLayout(row);
	h->setContentsMargins(12, 10, 12, 10);

	auto *badge = new QLabel(p->badge());
	badge->setFixedSize(42, 42);
	badge->setAlignment(Qt::AlignCenter);
	badge->setStyleSheet(QStringLiteral("background:%1;color:%2;border-radius:10px;font-weight:bold;")
				     .arg(p->color().name(), p->color().lightness() > 150 ? "#111" : "#fff"));
	h->addWidget(badge);

	auto *info = new QVBoxLayout();
	auto *name = new QLabel(p->name());
	name->setStyleSheet("font-weight:bold;font-size:14px;");
	auto *status = new QLabel();
	status->setObjectName("hint");
	status->setWordWrap(true);
	status->setTextInteractionFlags(Qt::TextSelectableByMouse);
	info->addWidget(name);
	info->addWidget(status);
	h->addLayout(info, 1);

	auto *canvas = new QComboBox();
	canvas->addItem(QStringLiteral("عريض 16:9"), int(Canvas::Wide));
	canvas->addItem(QStringLiteral("طولي 9:16"), int(Canvas::Tall));
	canvas->setCurrentIndex(p->canvas() == Canvas::Tall ? 1 : 0);
	canvas->setToolTip(QStringLiteral("أي شاشة تنبعت لهالمنصة"));
	connect(canvas, qOverload<int>(&QComboBox::activated), p,
		[p, canvas]() { p->setCanvas(Canvas(canvas->currentData().toInt())); });
	h->addWidget(canvas);

	QComboBox *fbTarget = nullptr;
	if (auto *fb = qobject_cast<Facebook *>(p)) {
		fbTarget = new QComboBox();
		fbTarget->setToolTip(QStringLiteral("وين ينزل البث: صفحتك الشخصية أو صفحة بتديرها"));
		h->addWidget(fbTarget);
		connect(fbTarget, qOverload<int>(&QComboBox::activated), fb,
			[fb, fbTarget]() { fb->setTarget(fbTarget->currentData().toString()); });
	}

	auto *enabled = new QCheckBox(QStringLiteral("مفعّل"));
	enabled->setChecked(p->enabled());
	enabled->setToolTip(QStringLiteral("ينبعت البث لهالمنصة لما تضغط «ابدأ البث»"));
	connect(enabled, &QCheckBox::toggled, p, [p](bool on) { p->setEnabled(on); });
	h->addWidget(enabled);

	auto *link = new QPushButton();
	link->setMinimumWidth(150);
	h->addWidget(link);

	auto refresh = [p, status, link, enabled, canvas, fbTarget]() {
		const bool linked = p->isLinked();
		if (linked) {
			const QString acc = p->accountName();
			status->setText(acc.isEmpty() ? QStringLiteral("مربوط ✓") : QStringLiteral("مربوط ✓ — %1").arg(acc));
			link->setText(QStringLiteral("فصل الحساب"));
			link->setObjectName("");
		} else {
			if (p->method() == LinkMethod::Login)
				status->setText(p->configured() ? QStringLiteral("سجّل دخول بحسابك، وبعدها البث بيشتغل لحاله بدون مفاتيح.")
								: QStringLiteral("تسجيل الدخول بـ %1 لسا مش مفعّل بهالنسخة.").arg(p->name()));
			else
				status->setText(static_cast<KeyPlatform *>(p)->needsServer()
							? QStringLiteral("بتحط عنوان الخادم ومفتاح البث مرة وحدة.")
							: QStringLiteral("بتحط مفتاح البث مرة وحدة بس."));
			link->setText(p->method() == LinkMethod::Login ? QStringLiteral("تسجيل الدخول بـ %1").arg(p->name())
								       : QStringLiteral("إضافة المفتاح"));
			link->setObjectName("primary");
		}
		// a build without this platform's app keys can't log in: don't offer a button that only errors
		const bool usable = linked || p->method() != LinkMethod::Login || p->configured();
		link->setEnabled(usable);
		if (!usable)
			link->setObjectName("");
		link->style()->unpolish(link);
		link->style()->polish(link);
		enabled->setEnabled(linked);
		canvas->setEnabled(linked);
		if (fbTarget) {
			auto *fb = static_cast<Facebook *>(p);
			fbTarget->clear();
			for (const Facebook::Target &t : fb->targets())
				fbTarget->addItem(t.name, t.id);
			fbTarget->setCurrentIndex(std::max(0, fbTarget->findData(fb->target())));
			fbTarget->setEnabled(linked);
			fbTarget->setVisible(linked);
		}
	};
	refresh();

	connect(link, &QPushButton::clicked, this, [this, p]() {
		if (OutputManager::get().streaming()) {
			QMessageBox::information(this, p->name(), QStringLiteral("وقّف البث أول قبل ما تغيّر الحسابات."));
			return;
		}
		if (p->isLinked()) {
			if (QMessageBox::question(this, p->name(), QStringLiteral("أكيد بدك تفصل حساب %1؟").arg(p->name())) ==
			    QMessageBox::Yes)
				p->unlink();
		} else {
			p->link(this);
		}
	});
	connect(p, &Platform::linkChanged, row, refresh);
	connect(p, &Platform::linkProgress, row, [status](const QString &m) { status->setText(m); });
	// the code to type on the platform's page: big, copied already, so the browser opening on top can't hide it
	connect(p, &Platform::linkCode, row, [this, p](const QString &code, const QString &url) {
		if (code.isEmpty())
			return;
		QGuiApplication::clipboard()->setText(code);
		auto *dlg = new QDialog(this);
		dlg->setAttribute(Qt::WA_DeleteOnClose);
		dlg->setWindowTitle(QStringLiteral("ربط %1").arg(p->name()));
		auto *v = new QVBoxLayout(dlg);
		auto *t1 = new QLabel(QStringLiteral("بصفحة %1 اللي انفتحت، الصق هالرمز (هو منسوخ، كبس Ctrl+V) وكمّل الموافقة:").arg(p->name()));
		t1->setWordWrap(true);
		v->addWidget(t1);
		auto *big = new QLabel(code);
		big->setAlignment(Qt::AlignCenter);
		big->setTextInteractionFlags(Qt::TextSelectableByMouse);
		big->setLayoutDirection(Qt::LeftToRight);
		big->setStyleSheet("font-size: 34px; font-weight: 700; letter-spacing: 4px; padding: 14px;");
		v->addWidget(big);
		auto *t2 = new QLabel(QStringLiteral("بعد ما توافق، البرنامج بيعرف لحاله وبتنسكّر هالنافذة."));
		t2->setObjectName("hint");
		t2->setWordWrap(true);
		v->addWidget(t2);
		auto *state = new QLabel();
		state->setWordWrap(true);
		state->setVisible(false);
		v->addWidget(state);
		auto *row2 = new QHBoxLayout();
		auto *check = new QPushButton(QStringLiteral("وافقت ✓ تحقّق هلأ"));
		auto *copy = new QPushButton(QStringLiteral("نسخ الرمز"));
		auto *open = new QPushButton(QStringLiteral("افتح صفحة %1").arg(p->name()));
		open->setObjectName("primary");
		auto *close = new QPushButton(QStringLiteral("سكّر"));
		row2->addWidget(open);
		row2->addWidget(check);
		row2->addWidget(copy);
		row2->addStretch(1);
		row2->addWidget(close);
		v->addLayout(row2);
		connect(copy, &QPushButton::clicked, dlg, [code, copy]() {
			QGuiApplication::clipboard()->setText(code);
			copy->setText(QStringLiteral("انّسخ ✓"));
		});
		connect(open, &QPushButton::clicked, dlg, [url]() { QDesktopServices::openUrl(QUrl(url)); });
		connect(check, &QPushButton::clicked, dlg, [p, state, dlg]() {
			state->setText(QStringLiteral("عم نسأل %1…").arg(p->name()));
			state->setVisible(true);
			dlg->adjustSize();
			p->checkLink();
		});
		connect(p, &Platform::linkProgress, dlg, [state, dlg](const QString &m) {
			state->setText(m);
			if (!state->isVisible()) {
				state->setVisible(true);
				dlg->adjustSize();
			}
		});
		connect(close, &QPushButton::clicked, dlg, &QDialog::close);
		connect(p, &Platform::linkChanged, dlg, &QDialog::close);
		connect(p, &Platform::linkFailed, dlg, &QDialog::close);
		connect(p, &Platform::linkCode, dlg, &QDialog::close); // shown again: keep one window
		dlg->show();
		dlg->raise();
		dlg->activateWindow();
	});
	connect(p, &Platform::linkFailed, row, [this, p, status, refresh](const QString &m) {
		refresh();
		status->setText(m);
		QMessageBox::warning(this, p->name(), m);
	});
	return row;
}

QWidget *SettingsDialog::pageAccounts()
{
	auto *w = new QWidget();
	auto *v = new QVBoxLayout(w);
	v->addWidget(hint(QStringLiteral("اربط حساباتك مرة وحدة. لما تضغط «ابدأ البث» البرنامج بيبث على كل المنصات المفعّلة "
					 "بنفس الوقت، وكل منصة بتاخد الشاشة يلي اخترتها (عريضة أو طولية).")));
	auto *loginBox = new QGroupBox(QStringLiteral("تسجيل دخول مباشر"));
	auto *lv = new QVBoxLayout(loginBox);
	auto *keyBox = new QGroupBox(QStringLiteral("بمفتاح البث"));
	auto *kv = new QVBoxLayout(keyBox);
	for (Platform *p : PlatformRegistry::get().all())
		(p->method() == LinkMethod::Login ? lv : kv)->addWidget(accountRow(p));
	v->addWidget(loginBox);
	v->addWidget(keyBox);
	v->addStretch();
	return scrollPage(w);
}

QWidget *SettingsDialog::pageStream()
{
	Settings &s = Settings::get();
	auto *w = new QWidget();
	auto *form = new QFormLayout(w);
	m_title = new QLineEdit(s.text("stream/title", QStringLiteral("بث مباشر")));
	m_description = new QPlainTextEdit(s.text("stream/description"));
	m_description->setMaximumHeight(120);
	m_privacy = combo({{QStringLiteral("عام"), "public"}, {QStringLiteral("غير مدرج"), "unlisted"}, {QStringLiteral("خاص"), "private"}},
			  s.text("stream/privacy", "public"));
	form->addRow(QStringLiteral("عنوان البث"), m_title);
	form->addRow(QStringLiteral("الوصف"), m_description);
	form->addRow(QStringLiteral("الخصوصية (يوتيوب)"), m_privacy);
	form->addRow(hint(QStringLiteral("العنوان والوصف بينبعتوا لليوتيوب وفيسبوك وتويتش تلقائياً مع كل بث.")));
	return scrollPage(w);
}

QWidget *SettingsDialog::pageOutput()
{
	Settings &s = Settings::get();
	auto *w = new QWidget();
	auto *form = new QFormLayout(w);
	m_encoder = combo({{QStringLiteral("تلقائي (كرت الشاشة إذا متوفر)"), "auto"},
			   {"NVIDIA NVENC", "nvenc"},
			   {"AMD AMF", "amf"},
			   {"Intel Quick Sync", "qsv"},
			   {QStringLiteral("x264 (المعالج)"), "x264"}},
			  s.text("output/encoder", "auto"));
	m_quality = combo({{QStringLiteral("أعلى جودة (مستحسن)"), "high"},
			   {QStringLiteral("متوازن"), "balanced"},
			   {QStringLiteral("خفيف (جهاز ضعيف)"), "light"}},
			  s.text("output/quality", "high"));
	m_bitrateWide = spin(500, 51000, OutputManager::requestedBitrate(Canvas::Wide), " Kbps");
	m_bitrateTall = spin(500, 51000, OutputManager::requestedBitrate(Canvas::Tall), " Kbps");
	m_bitrateWide->setSingleStep(500);
	m_bitrateTall->setSingleStep(500);
	m_audioBitrate = spin(64, 320, s.integer("output/audio_bitrate", 160), " Kbps");
	m_audioBitrate->setSingleStep(32);
	m_keyint = spin(1, 10, s.integer("output/keyint", 2), QStringLiteral(" ثانية"));
	m_reconnect = new QCheckBox(QStringLiteral("إعادة الاتصال تلقائياً إذا انقطع البث"));
	m_reconnect->setChecked(s.flag("output/reconnect", true));
	m_retries = spin(1, 100, s.integer("output/reconnect_retries", 20));
	m_retryDelay = spin(1, 60, s.integer("output/reconnect_delay", 5), QStringLiteral(" ثانية"));
	m_lowLatency = new QCheckBox(QStringLiteral("وضع زمن تأخير منخفض (شبكة سريعة)"));
	m_lowLatency->setChecked(s.flag("output/low_latency", false));

	form->addRow(QStringLiteral("جودة الصورة"), m_quality);
	form->addRow(hint(QStringLiteral("«أعلى جودة» بيشغّل كرت الشاشة بأفضل إعداداته للبث المباشر. إذا الجهاز ضعيف وصار "
					 "في تقطيع، نزّلها لـ «متوازن» أو «خفيف».")));
	form->addRow(QStringLiteral("المرمّز"), m_encoder);
	form->addRow(QStringLiteral("معدل البت للشاشة العريضة"), m_bitrateWide);
	form->addRow(QStringLiteral("معدل البت للشاشة الطولية"), m_bitrateTall);
	form->addRow(QStringLiteral("معدل بت الصوت"), m_audioBitrate);
	form->addRow(QStringLiteral("فاصل الإطارات المفتاحية"), m_keyint);
	form->addRow(m_reconnect);
	form->addRow(QStringLiteral("عدد المحاولات"), m_retries);
	form->addRow(QStringLiteral("الانتظار بين المحاولات"), m_retryDelay);
	form->addRow(m_lowLatency);
	form->addRow(hint(QStringLiteral("كل المنصات يلي على نفس الشاشة بتتشارك مرمّز واحد، فالبث على 5 منصات ما بيتعب الجهاز "
					 "أكتر من بث واحد. بس لازم سرعة الرفع تكفي مجموع معدلات البت.")));

	// live estimate of the upload the enabled platforms need with these values
	auto *upload = new QLabel();
	upload->setWordWrap(true);
	upload->setObjectName("uploadEstimate");
	auto refresh = [this, upload]() {
		int total = 0, count = 0;
		QStringList notes;
		for (Platform *p : PlatformRegistry::get().active()) {
			const Canvas c = p->canvas();
			int kbps = c == Canvas::Wide ? m_bitrateWide->value() : m_bitrateTall->value();
			for (Platform *o : PlatformRegistry::get().active())
				if (o->canvas() == c && o->maxVideoKbps() > 0 && o->maxVideoKbps() < kbps)
					kbps = o->maxVideoKbps();
			if (p->maxVideoKbps() > 0 && (c == Canvas::Wide ? m_bitrateWide : m_bitrateTall)->value() > p->maxVideoKbps())
				notes << QStringLiteral("%1 بتقبل لحد %2").arg(p->name()).arg(p->maxVideoKbps());
			total += kbps + m_audioBitrate->value();
			count++;
		}
		if (count == 0) {
			upload->setText(QStringLiteral("ما في منصات مفعّلة هلق."));
			return;
		}
		QString text = QStringLiteral("<b>الرفع المطلوب للبث: حوالي %1 ميغابت/ثانية</b> لـ %2 منصات. "
					      "خلّي سرعة الرفع عندك أعلى من هيك بـ 30% على الأقل.")
				       .arg(total / 1000.0, 0, 'f', 1)
				       .arg(count);
		if (!notes.isEmpty())
			text += QStringLiteral("<br>بينزل تلقائياً للمنصات المحدودة: %1. والمنصات يلي على نفس الشاشة بتاخد أقل حد بيناتهن.")
					.arg(notes.join(QStringLiteral("، ")));
		upload->setText(text);
	};
	for (QSpinBox *sb : {m_bitrateWide, m_bitrateTall, m_audioBitrate})
		connect(sb, qOverload<int>(&QSpinBox::valueChanged), upload, refresh);
	refresh();
	form->addRow(upload);
	return scrollPage(w);
}

QWidget *SettingsDialog::pageRecording()
{
	Settings &s = Settings::get();
	auto *w = new QWidget();
	auto *form = new QFormLayout(w);
	auto *pathRow = new QHBoxLayout();
	m_recPath = new QLineEdit(s.text("record/path", Settings::defaultRecordingDir()));
	m_recPath->setLayoutDirection(Qt::LeftToRight);
	auto *browse = new QPushButton(QStringLiteral("تصفّح…"));
	connect(browse, &QPushButton::clicked, this, [this]() {
		const QString dir = QFileDialog::getExistingDirectory(this, QStringLiteral("مجلد التسجيلات"), m_recPath->text());
		if (!dir.isEmpty())
			m_recPath->setText(dir);
	});
	pathRow->addWidget(m_recPath, 1);
	pathRow->addWidget(browse);
	m_recFormat = combo({{QStringLiteral("MKV (الأأمن إذا انطفى الجهاز)"), "mkv"},
			     {"MP4", "mp4"},
			     {QStringLiteral("MP4 مجزّأ (آمن + متوافق)"), "fmp4"},
			     {"MOV", "mov"},
			     {"FLV", "flv"}},
			    s.text("record/format", "mkv"));
	m_recCanvas = combo({{QStringLiteral("الشاشة العريضة 16:9"), "wide"}, {QStringLiteral("الشاشة الطولية 9:16"), "tall"}},
			    s.text("record/canvas", "wide"));
	m_replaySeconds = spin(5, 600, s.integer("record/replay_seconds", 30), QStringLiteral(" ثانية"));
	form->addRow(QStringLiteral("مجلد التسجيلات"), pathRow);
	form->addRow(QStringLiteral("صيغة الملف"), m_recFormat);
	form->addRow(QStringLiteral("سجّل أي شاشة"), m_recCanvas);
	m_recQuality = combo({{QStringLiteral("عالية جداً (مستقلة عن البث)"), "high"},
			      {QStringLiteral("نفس جودة البث (أخف على الجهاز)"), "stream"}},
			     s.text("record/quality", "high"));
	form->addRow(QStringLiteral("جودة التسجيل"), m_recQuality);
	form->addRow(hint(QStringLiteral("«عالية جداً» بتسجّل بمرمّز خاص بمعدل بت أعلى بكتير من البث، فالفيديو المحفوظ بيطلع "
					 "أنقى للمونتاج والرفع لاحقاً.")));
	form->addRow(QStringLiteral("مدة الإعادة الفورية"), m_replaySeconds);
	return scrollPage(w);
}

QWidget *SettingsDialog::pageAudio()
{
	Settings &s = Settings::get();
	auto *w = new QWidget();
	auto *form = new QFormLayout(w);
	m_sampleRate = combo({{"48 kHz", 48000}, {"44.1 kHz", 44100}}, s.integer("audio/sample_rate", 48000));
	m_channels = combo({{QStringLiteral("ستيريو"), "stereo"}, {QStringLiteral("مونو"), "mono"}}, s.text("audio/channels", "stereo"));
	form->addRow(QStringLiteral("معدل العيّنة"), m_sampleRate);
	form->addRow(QStringLiteral("القنوات"), m_channels);
	m_enhanceMic = new QCheckBox(QStringLiteral("حسّن صوت أي مايك جديد تلقائياً (إزالة ضجيج + موازنة + منع تشويش)"));
	m_enhanceMic->setChecked(s.flag("audio/enhance_mic", true));
	form->addRow(m_enhanceMic);
	form->addRow(hint(QStringLiteral("المايك وصوت الكمبيوتر وأجهزتهم وفلاترهم بتنعدّل من خلاط الصوت، من زر القائمة وزر الفلاتر تحت كل صوت. "
					 "تغيير معدل العيّنة بيتطبّق بعد إعادة تشغيل البرنامج.")));
	return scrollPage(w);
}

QWidget *SettingsDialog::pageVideo()
{
	Settings &s = Settings::get();
	auto *w = new QWidget();
	auto *form = new QFormLayout(w);
	const QStringList wide = {"1920x1080", "2560x1440", "1280x720", "3840x2160"};
	const QStringList tall = {"1080x1920", "720x1280", "1440x2560"};
	m_wideBase = sizeCombo(wide, s.text("video/wide_base", "1920x1080"));
	m_wideOut = sizeCombo(wide + QStringList{"1664x936", "1536x864"}, s.text("video/wide_out", "1920x1080"));
	m_tallBase = sizeCombo(tall, s.text("video/tall_base", "1080x1920"));
	m_tallOut = sizeCombo(tall, s.text("video/tall_out", "1080x1920"));
	m_fps = combo({{"30", 30}, {"60", 60}, {"24", 24}, {"25", 25}, {"50", 50}}, s.integer("video/fps", 60));
	m_scale = combo({{QStringLiteral("Lanczos (أوضح)"), "lanczos"}, {"Bicubic", "bicubic"}, {QStringLiteral("Bilinear (أسرع)"), "bilinear"}},
			s.text("video/scale", "lanczos"));

	auto *wideBox = new QGroupBox(QStringLiteral("الشاشة العريضة 16:9"));
	auto *wf = new QFormLayout(wideBox);
	wf->addRow(QStringLiteral("دقة اللوحة"), m_wideBase);
	wf->addRow(QStringLiteral("دقة البث"), m_wideOut);
	auto *tallBox = new QGroupBox(QStringLiteral("الشاشة الطولية 9:16"));
	auto *tf = new QFormLayout(tallBox);
	tf->addRow(QStringLiteral("دقة اللوحة"), m_tallBase);
	tf->addRow(QStringLiteral("دقة البث"), m_tallOut);
	form->addRow(wideBox);
	form->addRow(tallBox);
	form->addRow(QStringLiteral("الإطارات بالثانية"), m_fps);
	form->addRow(QStringLiteral("فلتر التصغير"), m_scale);
	form->addRow(hint(QStringLiteral("تغييرات الفيديو بتتطبّق لما يكون البث والتسجيل واقفين.")));
	return scrollPage(w);
}

QWidget *SettingsDialog::pageHotkeys()
{
	Settings &s = Settings::get();
	auto *w = new QWidget();
	auto *form = new QFormLayout(w);
	const QList<QPair<QString, QString>> keys = {
		{"stream", QStringLiteral("بدء / إيقاف البث")},
		{"record", QStringLiteral("بدء / إيقاف التسجيل")},
		{"replay", QStringLiteral("حفظ الإعادة الفورية")},
		{"mute_mic", QStringLiteral("كتم / فتح المايك")},
		{"canvas", QStringLiteral("تبديل عريض / طولي")},
	};
	const QHash<QString, QString> defaults = {
		{"stream", "Ctrl+Shift+S"}, {"record", "Ctrl+Shift+R"}, {"replay", "Ctrl+Shift+P"}, {"mute_mic", "Ctrl+Shift+M"}, {"canvas", ""}};
	for (const auto &k : keys) {
		auto *edit = new QKeySequenceEdit(QKeySequence(s.text("hotkeys/" + k.first, defaults.value(k.first))));
		auto *clear = new QPushButton(QStringLiteral("مسح"));
		connect(clear, &QPushButton::clicked, edit, &QKeySequenceEdit::clear);
		auto *row = new QHBoxLayout();
		row->addWidget(edit, 1);
		row->addWidget(clear);
		form->addRow(k.second, row);
		m_hotkeys.insert(k.first, edit);
	}
	form->addRow(hint(QStringLiteral("الاختصارات بتشتغل والبرنامج مفتوح. وفي اختصار على سطح المكتب «Livey Studio — تسجيل فوري» "
					 "واختصاره Ctrl+Alt+R، بيفتح البرنامج وبيبلّش التسجيل بكبسة وحدة، حتى لو البرنامج مسكّر.")));
	return scrollPage(w);
}

QWidget *SettingsDialog::pageAdvanced()
{
	auto *w = new QWidget();
	auto *v = new QVBoxLayout(w);
	auto *openConfig = new QPushButton(QStringLiteral("فتح مجلد الإعدادات والمشاهد"));
	auto *openLogs = new QPushButton(QStringLiteral("فتح مجلد السجلات (Logs)"));
	connect(openConfig, &QPushButton::clicked, this,
		[]() { QDesktopServices::openUrl(QUrl::fromLocalFile(Settings::configDir())); });
	connect(openLogs, &QPushButton::clicked, this,
		[]() { QDesktopServices::openUrl(QUrl::fromLocalFile(Settings::configDir() + "/logs")); });
	v->addWidget(openConfig);
	v->addWidget(openLogs);
	v->addWidget(hint(QStringLiteral("رموز تسجيل الدخول ومفاتيح البث محفوظة بـ «مدير بيانات الاعتماد» بويندوز، مش بملف الإعدادات.")));
	v->addStretch();
	auto *version = new QLabel(QStringLiteral("Livey Studio %1 — مبني على libobs %2").arg(LS_VERSION, QT_UTF8(obs_get_version_string())));
	version->setObjectName("hint");
	v->addWidget(version);
	return scrollPage(w);
}

// ---------------------------------------------------------------- save

SettingsDialog::~SettingsDialog()
{
	if (!m_saved && m_font->currentData().toString() != m_originalFont)
		Theme::applyFont(m_originalFont);
	if (!m_saved && m_theme->currentData().toString() != m_originalTheme)
		Theme::setTheme(m_originalTheme);
}

void SettingsDialog::save()
{
	Settings &s = Settings::get();
	m_saved = true;
	s.setValue("app/font", m_font->currentData());
	s.setValue("app/theme", m_theme->currentData());
	s.setValue("app/language", m_language->currentData());
	s.setValue("app/confirm_start", m_confirmStart->isChecked());
	s.setValue("app/confirm_stop", m_confirmStop->isChecked());
	s.setValue("app/record_with_stream", m_recordWithStream->isChecked());
	s.setValue("app/hover_sounds", m_hoverSounds->isChecked());
	s.setValue("app/hover_sound", m_hoverStyle->currentData());
	s.setValue("app/hover_volume", m_hoverVolume->value());
	UiSounds::reload();

	s.setValue("stream/title", m_title->text().trimmed());
	s.setValue("stream/description", m_description->toPlainText());
	s.setValue("stream/privacy", m_privacy->currentData());

	s.setValue("output/encoder", m_encoder->currentData());
	s.setValue("output/bitrate_wide", m_bitrateWide->value());
	s.setValue("output/bitrate_tall", m_bitrateTall->value());
	s.setValue("output/audio_bitrate", m_audioBitrate->value());
	s.setValue("output/keyint", m_keyint->value());
	s.setValue("output/quality", m_quality->currentData());
	s.setValue("output/reconnect", m_reconnect->isChecked());
	s.setValue("output/reconnect_retries", m_retries->value());
	s.setValue("output/reconnect_delay", m_retryDelay->value());
	s.setValue("output/low_latency", m_lowLatency->isChecked());

	s.setValue("record/path", m_recPath->text().trimmed());
	s.setValue("record/format", m_recFormat->currentData());
	s.setValue("record/canvas", m_recCanvas->currentData());
	s.setValue("record/quality", m_recQuality->currentData());
	s.setValue("audio/enhance_mic", m_enhanceMic->isChecked());
	s.setValue("record/replay_seconds", m_replaySeconds->value());

	s.setValue("audio/sample_rate", m_sampleRate->currentData());
	s.setValue("audio/channels", m_channels->currentData());

	for (auto it = m_hotkeys.begin(); it != m_hotkeys.end(); ++it)
		s.setValue("hotkeys/" + it.key(), it.value()->keySequence().toString(QKeySequence::PortableText));

	const QStringList videoKeys = {"video/wide_base", "video/wide_out", "video/tall_base", "video/tall_out", "video/fps", "video/scale"};
	QStringList before;
	for (const QString &k : videoKeys)
		before << s.text(k);
	s.setValue("video/wide_base", m_wideBase->currentText().trimmed());
	s.setValue("video/wide_out", m_wideOut->currentText().trimmed());
	s.setValue("video/tall_base", m_tallBase->currentText().trimmed());
	s.setValue("video/tall_out", m_tallOut->currentText().trimmed());
	s.setValue("video/fps", m_fps->currentData());
	s.setValue("video/scale", m_scale->currentData());
	QStringList after;
	for (const QString &k : videoKeys)
		after << s.text(k);
	s.sync();

	if (before != after) {
		if (OutputManager::get().anyActive())
			QMessageBox::information(this, QStringLiteral("الفيديو"),
						 QStringLiteral("إعدادات الفيديو انحفظت، وبتتطبّق لما توقف البث والتسجيل وترجع تفتح الإعدادات وتحفظ."));
		else if (!ObsCore::get().resetVideo())
			QMessageBox::warning(this, QStringLiteral("الفيديو"), QStringLiteral("ما قدرنا نطبّق إعدادات الفيديو."));
	}
	emit hotkeysChanged();
}
