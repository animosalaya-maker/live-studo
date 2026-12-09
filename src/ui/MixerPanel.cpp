#include "MixerPanel.h"

#include "AddSourceDialog.h"
#include "FiltersDialog.h"
#include "PropertiesDialog.h"
#include "Theme.h"
#include "obs/ObsCore.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QEvent>
#include <QScrollArea>
#include <QSlider>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

static const float kMinDb = -60.0f;

// ---------------------------------------------------------------- LevelMeter

LevelMeter::LevelMeter(QWidget *parent) : QWidget(parent)
{
	m_level[0] = kMinDb;
	m_level[1] = kMinDb;
	setMinimumWidth(10);
	setMinimumHeight(30);
}

void LevelMeter::setLevels(float l, float r)
{
	m_level[0] = std::isfinite(l) ? l : kMinDb;
	m_level[1] = std::isfinite(r) ? r : kMinDb;
}

void LevelMeter::decay()
{
	for (int i = 0; i < 2; i++) {
		const float target = std::max(kMinDb, m_level[i].load());
		// fast attack, slow release
		m_shown[i] = target > m_shown[i] ? target : std::max(target, m_shown[i] - 1.5f);
		if (m_shown[i] >= m_hold[i]) {
			m_hold[i] = m_shown[i];
			m_holdTicks[i] = 30;
		} else if (--m_holdTicks[i] <= 0) {
			m_hold[i] = std::max(kMinDb, m_hold[i] - 1.0f);
		}
	}
	update();
}

static float dbToPos(float db)
{
	return std::clamp((db - kMinDb) / -kMinDb, 0.0f, 1.0f);
}

void LevelMeter::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	const int h = height();
	const int barW = (width() - 2) / 2;
	const Theme::Palette &t = Theme::current();
	p.fillRect(rect(), t.raised);
	for (int ch = 0; ch < 2; ch++) {
		const int x = ch * (barW + 2);
		const QRect bar(x, 0, barW, h);
		p.fillRect(bar, t.input);
		const int filled = int(dbToPos(m_shown[ch]) * h);
		QLinearGradient g(0, h, 0, 0);
		const QColor ok = m_muted ? t.disabled : Theme::ok;
		const QColor warn = m_muted ? t.disabled : QColor("#f6c24a");
		const QColor hot = m_muted ? t.muted : Theme::live;
		g.setColorAt(0.0, ok);
		g.setColorAt(dbToPos(-20.0f), ok);
		g.setColorAt(dbToPos(-9.0f), warn);
		g.setColorAt(1.0, hot);
		p.fillRect(QRect(x, h - filled, barW, filled), g);
		const int holdY = h - int(dbToPos(m_hold[ch]) * h);
		p.fillRect(QRect(x, std::max(0, holdY - 1), barW, 2), m_hold[ch] > -9.0f ? Theme::live : t.text);
	}
	// scale ticks every 10 dB
	QColor tick = t.text;
	tick.setAlpha(30);
	p.setPen(tick);
	for (int db = -10; db > int(kMinDb); db -= 10) {
		const int y = h - int(dbToPos(float(db)) * h);
		p.drawLine(0, y, width(), y);
	}
}

// ---------------------------------------------------------------- MixerStrip

MixerStrip::MixerStrip(obs_source_t *source, QWidget *parent) : QFrame(parent), m_source(source)
{
	setFixedWidth(76);
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(4, 4, 4, 4);
	v->setSpacing(2);

	m_name = new QLabel(QT_UTF8(obs_source_get_name(source)));
	m_name->setAlignment(Qt::AlignCenter);
	m_name->setObjectName("stripName");
	m_name->setToolTip(m_name->text());
	m_name->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed); // long names are clipped, never widen the strip

	v->addWidget(m_name);

	m_db = new QLabel();
	m_db->setAlignment(Qt::AlignCenter);
	m_db->setObjectName("stripDb");
	v->addWidget(m_db);

	auto *mid = new QHBoxLayout();
	mid->setSpacing(4);
	m_meter = new LevelMeter();
	m_slider = new QSlider(Qt::Vertical);
	m_slider->setRange(0, 1000);
	m_slider->setToolTip(QStringLiteral("ارفع / وطّي الصوت"));
	mid->addStretch();
	mid->addWidget(m_meter);
	mid->addWidget(m_slider);
	mid->addStretch();
	// meter on the left of the fader whatever the UI direction
	auto *midBox = new QWidget();
	midBox->setLayoutDirection(Qt::LeftToRight);
	midBox->setLayout(mid);
	v->addWidget(midBox, 1);

	auto *buttons = new QHBoxLayout();
	buttons->setSpacing(1);
	m_mute = Theme::iconButton("speaker", QStringLiteral("كتم"));
	m_mute->setCheckable(true);
	auto *fx = Theme::iconButton("filter", QStringLiteral("فلاتر الصوت"));
	auto *more = Theme::iconButton("dots", QStringLiteral("خيارات"));
	for (QToolButton *b : {m_mute, fx, more}) { // small round buttons so three fit in a strip
		b->setFixedSize(20, 20);
		b->setIconSize(QSize(11, 11));
	}
	buttons->addStretch();
	buttons->addWidget(m_mute);
	buttons->addWidget(fx);
	buttons->addWidget(more);
	buttons->addStretch();
	v->addLayout(buttons);

	m_fader = obs_fader_create(OBS_FADER_LOG);
	obs_fader_attach_source(m_fader, source);
	m_volmeter = obs_volmeter_create(OBS_FADER_LOG);
	obs_volmeter_attach_source(m_volmeter, source);
	obs_fader_add_callback(m_fader, onFader, this);
	obs_volmeter_add_callback(m_volmeter, onVolmeter, this);
	signal_handler_t *sh = obs_source_get_signal_handler(source);
	signal_handler_connect(sh, "mute", onMute, this);
	signal_handler_connect(sh, "rename", onRename, this);

	m_slider->setValue(int(obs_fader_get_deflection(m_fader) * 1000.0f));
	connect(m_slider, &QSlider::valueChanged, this, [this](int v) {
		obs_fader_set_deflection(m_fader, float(v) / 1000.0f);
		updateVolumeLabel();
	});
	connect(m_mute, &QToolButton::toggled, this, [this](bool on) {
		if (obs_source_muted(m_source) != on)
			obs_source_set_muted(m_source, on);
		updateMute();
	});
	connect(fx, &QToolButton::clicked, this, [this]() { (new FiltersDialog(m_source, window()))->show(); });
	connect(more, &QToolButton::clicked, this, &MixerStrip::showMenu);
	updateVolumeLabel();
	updateMute();
}

MixerStrip::~MixerStrip()
{
	signal_handler_t *sh = obs_source_get_signal_handler(m_source);
	signal_handler_disconnect(sh, "mute", onMute, this);
	signal_handler_disconnect(sh, "rename", onRename, this);
	obs_volmeter_remove_callback(m_volmeter, onVolmeter, this);
	obs_fader_remove_callback(m_fader, onFader, this);
	obs_volmeter_destroy(m_volmeter);
	obs_fader_destroy(m_fader);
}

void MixerStrip::updateVolumeLabel()
{
	const float db = obs_fader_get_db(m_fader);
	m_db->setText(db <= -96.0f ? QStringLiteral("-∞ dB") : QStringLiteral("%1 dB").arg(double(db), 0, 'f', 1));
}

void MixerStrip::updateMute()
{
	const bool muted = obs_source_muted(m_source);
	const QSignalBlocker b(m_mute);
	m_mute->setChecked(muted);
	Theme::setButtonIcon(m_mute, muted ? "speaker-off" : "speaker");
	m_mute->setToolTip(muted ? QStringLiteral("رجّع الصوت") : QStringLiteral("كتم"));
	m_meter->setMuted(muted);
}

void MixerStrip::onVolmeter(void *data, const float[MAX_AUDIO_CHANNELS], const float peak[MAX_AUDIO_CHANNELS],
			    const float[MAX_AUDIO_CHANNELS])
{
	auto *self = static_cast<MixerStrip *>(data);
	const float r = std::isfinite(peak[1]) && peak[1] > -1000.0f ? peak[1] : peak[0];
	self->m_meter->setLevels(peak[0], r);
}

void MixerStrip::onFader(void *data, float)
{
	auto *self = static_cast<MixerStrip *>(data);
	QMetaObject::invokeMethod(
		self,
		[self]() {
			const QSignalBlocker b(self->m_slider);
			self->m_slider->setValue(int(obs_fader_get_deflection(self->m_fader) * 1000.0f));
			self->updateVolumeLabel();
		},
		Qt::QueuedConnection);
}

void MixerStrip::onMute(void *data, calldata_t *)
{
	auto *self = static_cast<MixerStrip *>(data);
	QMetaObject::invokeMethod(self, [self]() { self->updateMute(); }, Qt::QueuedConnection);
}

void MixerStrip::onRename(void *data, calldata_t *)
{
	auto *self = static_cast<MixerStrip *>(data);
	QMetaObject::invokeMethod(
		self,
		[self]() {
			self->m_name->setText(QT_UTF8(obs_source_get_name(self->m_source)));
			self->m_name->setToolTip(self->m_name->text());
		},
		Qt::QueuedConnection);
}

void MixerStrip::showMenu()
{
	QMenu menu(this);
	OBSSource src = m_source;
	menu.addAction(QStringLiteral("الجهاز والخصائص…"), this, [this, src]() { (new PropertiesDialog(src, window()))->show(); });
	menu.addAction(QStringLiteral("فلاتر الصوت…"), this, [this, src]() { (new FiltersDialog(src, window()))->show(); });
	menu.addAction(QStringLiteral("تحسين الصوت بكبسة وحدة"), this, [this, src]() {
		const int added = ObsCore::enhanceVoice(src);
		QMessageBox::information(window(), QStringLiteral("تحسين الصوت"),
					 added > 0 ? QStringLiteral("انضاف إزالة الضجيج وموازنة الصوت ومنع التشويش. "
								    "بتقدر تعدّلهن من «فلاتر الصوت».")
						   : QStringLiteral("هالصوت محسّن من قبل."));
	});
	menu.addAction(QStringLiteral("إعادة تسمية…"), this, [this, src]() {
		bool ok = false;
		const QString name = QInputDialog::getText(this, QStringLiteral("إعادة تسمية"), QStringLiteral("الاسم"),
							   QLineEdit::Normal, QT_UTF8(obs_source_get_name(src)), &ok);
		if (ok && !name.trimmed().isEmpty())
			obs_source_set_name(src, ObsCore::get().uniqueSourceName(name.trimmed()).toUtf8().constData());
	});

	QMenu *monitor = menu.addMenu(QStringLiteral("سماع الصوت بالسماعة"));
	const obs_monitoring_type cur = obs_source_get_monitoring_type(src);
	const QList<QPair<QString, obs_monitoring_type>> modes = {
		{QStringLiteral("لا (بس للبث)"), OBS_MONITORING_TYPE_NONE},
		{QStringLiteral("سماع + بث"), OBS_MONITORING_TYPE_MONITOR_AND_OUTPUT},
		{QStringLiteral("سماع فقط (بدون بث)"), OBS_MONITORING_TYPE_MONITOR_ONLY},
	};
	for (const auto &m : modes) {
		QAction *a = monitor->addAction(m.first);
		a->setCheckable(true);
		a->setChecked(cur == m.second);
		const obs_monitoring_type t = m.second;
		connect(a, &QAction::triggered, this, [src, t]() { obs_source_set_monitoring_type(src, t); });
	}

	QAction *mono = menu.addAction(QStringLiteral("تحويل لـ Mono"));
	mono->setCheckable(true);
	mono->setChecked(obs_source_get_flags(src) & OBS_SOURCE_FLAG_FORCE_MONO);
	connect(mono, &QAction::toggled, this, [src](bool on) {
		uint32_t f = obs_source_get_flags(src);
		obs_source_set_flags(src, on ? (f | OBS_SOURCE_FLAG_FORCE_MONO) : (f & ~OBS_SOURCE_FLAG_FORCE_MONO));
	});

	menu.addSeparator();
	menu.addAction(QStringLiteral("حذف الصوت"), this, [this, src]() {
		if (QMessageBox::question(window(), QStringLiteral("حذف الصوت"),
					  QStringLiteral("أكيد بدك تحذف «%1»؟").arg(QT_UTF8(obs_source_get_name(src)))) ==
		    QMessageBox::Yes) {
			OBSSource keep = src;
			QTimer::singleShot(0, &ObsCore::get(), [keep]() { ObsCore::get().removeGlobalAudio(keep); });
		}
	});
	menu.exec(QCursor::pos());
}

// ---------------------------------------------------------------- MixerPanel

MixerPanel::MixerPanel(QWidget *parent) : QFrame(parent)
{
	setObjectName("panel");
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(10, 8, 10, 8);
	layout->setSpacing(4);
	auto *header = new QHBoxLayout();
	auto *title = new QLabel(QStringLiteral("خلاط الصوت"));
	title->setObjectName("panelTitle");
	auto *add = Theme::iconButton("plus", QStringLiteral("إضافة صوت (مايك، صوت الكمبيوتر، صوت تطبيق)"));
	add->setPopupMode(QToolButton::InstantPopup);
	auto *menu = new QMenu(add);
	add->setMenu(menu);
	header->setContentsMargins(0, 0, 0, 0);
	header->addWidget(title);
	header->addStretch();
	header->addWidget(add, 0, Qt::AlignTop);
	layout->addLayout(header);

	connect(menu, &QMenu::aboutToShow, this, [this, menu]() {
		menu->clear();
		menu->addSection(QStringLiteral("صوت دائم (بكل المشاهد)"));
		for (const SourceType &t : SourceTypes::audioList()) {
			const QString id = t.id;
			menu->addAction(Theme::icon("plus"), t.name, this, [this, id]() {
				if (!AddSourceDialog::run(id, window(), true))
					QMessageBox::information(window(), QStringLiteral("إضافة صوت"),
								 QStringLiteral("وصلت للحد (5 أصوات دائمة). احذف واحد أو ضيف الصوت كمصدر بالمشهد."));
			});
		}
	});

	auto *scroll = new QScrollArea();
	scroll->setWidgetResizable(true);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
	scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *content = new QWidget();
	m_strips = new QHBoxLayout(content);
	m_strips->setContentsMargins(0, 0, 0, 0);
	m_strips->setSpacing(5);
	m_empty = new QLabel(QStringLiteral("ما في أصوات بالمشهد.\nاضغط + فوق لتضيف مايك أو صوت الكمبيوتر."));
	m_empty->setAlignment(Qt::AlignCenter);
	m_empty->setWordWrap(true);
	m_empty->setObjectName("emptyHint");
	m_strips->addWidget(m_empty, 1);
	m_strips->addStretch();
	scroll->setWidget(content);
	layout->addWidget(scroll, 1);
	// strips always exactly as tall as the visible area (the wrapped names would
	// otherwise make QScrollArea size them taller and hide the buttons at the bottom)
	struct FitHeight : QObject {
		QWidget *content;
		FitHeight(QObject *parent, QWidget *c) : QObject(parent), content(c) {}
		bool eventFilter(QObject *obj, QEvent *ev) override
		{
			if (ev->type() == QEvent::Resize)
				content->setFixedHeight(static_cast<QWidget *>(obj)->height());
			return false;
		}
	};
	scroll->viewport()->installEventFilter(new FitHeight(scroll, content));

	m_timer = new QTimer(this);
	m_timer->setInterval(33);
	connect(m_timer, &QTimer::timeout, this, [this]() {
		for (MixerStrip *s : m_list)
			s->meter()->decay();
	});
	m_timer->start();

	connect(&ObsCore::get(), &ObsCore::audioSourcesChanged, this, &MixerPanel::reload);
	connect(&ObsCore::get(), &ObsCore::sourcesChanged, this, &MixerPanel::reload);
	reload();
}

void MixerPanel::reload()
{
	const std::vector<obs_source_t *> sources = ObsCore::get().mixerSources();
	// unchanged? keep the strips (meters keep running smoothly)
	if (sources.size() == size_t(m_list.size())) {
		bool same = true;
		for (size_t i = 0; i < sources.size(); i++)
			same = same && m_list[int(i)]->source() == sources[i];
		if (same)
			return;
	}
	qDeleteAll(m_list);
	m_list.clear();
	for (obs_source_t *src : sources) {
		auto *strip = new MixerStrip(src);
		m_strips->insertWidget(m_strips->count() - 1, strip);
		m_list.append(strip);
	}
	m_empty->setVisible(m_list.isEmpty());
}
