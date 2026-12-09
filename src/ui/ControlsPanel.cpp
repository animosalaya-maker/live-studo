#include "ControlsPanel.h"

#include "app/Settings.h"
#include "Theme.h"
#include "obs/OutputManager.h"

#include <QGraphicsDropShadowEffect>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QToolButton>
#include <QStyle>
#include <QVBoxLayout>

ControlsPanel::ControlsPanel(QWidget *parent) : QFrame(parent)
{
	setObjectName("panel");
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(10, 10, 10, 10);
	layout->setSpacing(4);
	auto *title = new QLabel(QStringLiteral("التحكم"));
	title->setObjectName("panelTitle");
	layout->addWidget(title);

	m_stream = new QPushButton();
	m_stream->setObjectName("goLive");
	m_stream->setMinimumHeight(34);
	m_record = new QPushButton();
	m_replay = new QPushButton();
	m_saveReplay = Theme::iconButton("save", QStringLiteral("احفظ آخر ثواني (الإعادة الفورية)"));
	m_vcam = new QPushButton();
	auto *settings = new QPushButton(QStringLiteral("الإعدادات"));
	auto *exit = new QPushButton(QStringLiteral("خروج"));
	exit->setObjectName("danger");

	// the buttons scroll when the panel is made short, so the preview above can
	// be dragged as big as the user likes
	auto *body = new QWidget();
	auto *bl = new QVBoxLayout(body);
	bl->setContentsMargins(0, 2, 0, 2);
	bl->setSpacing(5);
	bl->addWidget(m_stream);
	bl->addWidget(m_record);
	auto *replayRow = new QHBoxLayout();
	replayRow->addWidget(m_replay, 1);
	replayRow->addWidget(m_saveReplay);
	bl->addLayout(replayRow);
	bl->addWidget(m_vcam);
	bl->addStretch();
	auto *bottomRow = new QHBoxLayout();
	bottomRow->setSpacing(5);
	bottomRow->addWidget(settings, 1);
	bottomRow->addWidget(exit, 1);
	bl->addLayout(bottomRow);
	auto *scroll = new QScrollArea();
	scroll->setWidgetResizable(true);
	scroll->setFrameShape(QFrame::NoFrame);
	scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	scroll->setWidget(body);
	scroll->setMinimumHeight(60);
	layout->addWidget(scroll, 1);

	OutputManager &out = OutputManager::get();
	connect(m_stream, &QPushButton::clicked, this, &ControlsPanel::toggleStreaming);
	connect(m_record, &QPushButton::clicked, this, &ControlsPanel::toggleRecording);
	connect(m_replay, &QPushButton::clicked, this, [this, &out]() {
		if (out.replayActive()) {
			out.stopReplay();
		} else {
			QString err;
			if (!out.startReplay(err))
				QMessageBox::warning(window(), QStringLiteral("الإعادة الفورية"), err);
		}
		refresh();
	});
	connect(m_saveReplay, &QPushButton::clicked, this, [&out]() { out.saveReplay(); });
	connect(m_vcam, &QPushButton::clicked, this, [this, &out]() {
		if (out.virtualCamActive()) {
			out.stopVirtualCam();
		} else {
			QString err;
			if (!out.startVirtualCam(err))
				QMessageBox::warning(window(), QStringLiteral("الكاميرا الافتراضية"), err);
		}
		refresh();
	});
	connect(settings, &QPushButton::clicked, this, &ControlsPanel::settingsRequested);
	connect(exit, &QPushButton::clicked, this, &ControlsPanel::exitRequested);

	connect(&out, &OutputManager::streamingChanged, this, &ControlsPanel::refresh);
	connect(&out, &OutputManager::recordingChanged, this, &ControlsPanel::refresh);
	connect(&out, &OutputManager::replayChanged, this, &ControlsPanel::refresh);
	connect(&out, &OutputManager::virtualCamChanged, this, &ControlsPanel::refresh);
	connect(&out, &OutputManager::destinationsChanged, this, &ControlsPanel::refresh);
	connect(Theme::notifier(), &Theme::Notifier::changed, this, &ControlsPanel::refresh);
	refresh();
}

void ControlsPanel::toggleStreaming()
{
	OutputManager &out = OutputManager::get();
	Settings &s = Settings::get();
	if (out.streaming()) {
		if (s.flag("app/confirm_stop", true) &&
		    QMessageBox::question(window(), QStringLiteral("إيقاف البث"), QStringLiteral("أكيد بدك توقف البث على كل المنصات؟")) !=
			    QMessageBox::Yes)
			return;
		out.stopStreaming();
		if (s.flag("app/record_with_stream", false) && out.recording())
			out.stopRecording();
	} else {
		if (s.flag("app/confirm_start", false) &&
		    QMessageBox::question(window(), QStringLiteral("بدء البث"), QStringLiteral("نبلّش البث هلق؟")) != QMessageBox::Yes)
			return;
		out.startStreaming();
		if (s.flag("app/record_with_stream", false) && !out.recording()) {
			QString err;
			out.startRecording(err);
		}
	}
	refresh();
}

void ControlsPanel::toggleRecording()
{
	OutputManager &out = OutputManager::get();
	if (out.recording()) {
		out.stopRecording();
	} else {
		QString err;
		if (!out.startRecording(err))
			QMessageBox::warning(window(), QStringLiteral("التسجيل"), err);
	}
	refresh();
}

void ControlsPanel::refresh()
{
	OutputManager &out = OutputManager::get();
	const bool streaming = out.streaming();
	m_stream->setText(streaming ? QStringLiteral("⏹ إيقاف البث") : QStringLiteral("● ابدأ البث"));
	m_stream->setObjectName(streaming ? "live" : "goLive");
	m_stream->style()->unpolish(m_stream);
	m_stream->style()->polish(m_stream);
	// soft glow under the main button: theme colour, red while live
	auto *glow = qobject_cast<QGraphicsDropShadowEffect *>(m_stream->graphicsEffect());
	if (!glow) {
		glow = new QGraphicsDropShadowEffect(m_stream);
		glow->setBlurRadius(18);
		glow->setOffset(0, 2);
		m_stream->setGraphicsEffect(glow);
	}
	QColor glowColor = Theme::live; // red glow under the red button, softer until live
	glowColor.setAlpha(streaming ? 130 : 80);
	glow->setColor(glowColor);

	const bool rec = out.recording();
	m_record->setText(rec ? QStringLiteral("⏹ إيقاف التسجيل") : QStringLiteral("⏺ ابدأ التسجيل"));
	m_record->setObjectName(rec ? "live" : "");
	m_record->style()->unpolish(m_record);
	m_record->style()->polish(m_record);

	const bool replay = out.replayActive();
	m_replay->setText(replay ? QStringLiteral("إيقاف الإعادة") : QStringLiteral("الإعادة الفورية"));
	m_saveReplay->setEnabled(replay);
	m_vcam->setText(out.virtualCamActive() ? QStringLiteral("إيقاف الكاميرا الافتراضية")
					       : QStringLiteral("الكاميرا الافتراضية"));
}
