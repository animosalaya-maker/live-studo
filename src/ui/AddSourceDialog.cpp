#include "AddSourceDialog.h"

#include "PropertiesDialog.h"
#include "obs/ObsCore.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>
#include <cstring>

static const QHash<QString, QString> &arabicNames()
{
	static const QHash<QString, QString> names = {
		{"browser_source", QStringLiteral("متصفح (رابط / تنبيهات)")},
		{"dshow_input", QStringLiteral("كاميرا")},
		{"v4l2_input", QStringLiteral("كاميرا")},
		{"av_capture_input", QStringLiteral("كاميرا")},
		{"image_source", QStringLiteral("صورة")},
		{"slideshow", QStringLiteral("عرض صور")},
		{"slideshow_v2", QStringLiteral("عرض صور")},
		{"ffmpeg_source", QStringLiteral("فيديو / ملف وسائط")},
		{"vlc_source", QStringLiteral("قائمة فيديوهات (VLC)")},
		{"monitor_capture", QStringLiteral("التقاط الشاشة")},
		{"xshm_input", QStringLiteral("التقاط الشاشة")},
		{"xshm_input_v2", QStringLiteral("التقاط الشاشة")},
		{"pipewire-desktop-capture-source", QStringLiteral("التقاط الشاشة")},
		{"pipewire-screen-capture-source", QStringLiteral("التقاط الشاشة")},
		{"window_capture", QStringLiteral("التقاط نافذة")},
		{"xcomposite_input", QStringLiteral("التقاط نافذة")},
		{"pipewire-window-capture-source", QStringLiteral("التقاط نافذة")},
		{"game_capture", QStringLiteral("التقاط لعبة")},
		{"text_gdiplus", QStringLiteral("نص")},
		{"text_gdiplus_v2", QStringLiteral("نص")},
		{"text_gdiplus_v3", QStringLiteral("نص")},
		{"text_ft2_source", QStringLiteral("نص")},
		{"text_ft2_source_v2", QStringLiteral("نص")},
		{"color_source", QStringLiteral("لون")},
		{"color_source_v3", QStringLiteral("لون")},
		{"wasapi_input_capture", QStringLiteral("مايك / مدخل صوت")},
		{"wasapi_output_capture", QStringLiteral("صوت الكمبيوتر")},
		{"wasapi_process_output_capture", QStringLiteral("صوت تطبيق معيّن")},
		{"pulse_input_capture", QStringLiteral("مايك / مدخل صوت")},
		{"pulse_output_capture", QStringLiteral("صوت الكمبيوتر")},
		{"alsa_input_capture", QStringLiteral("مدخل صوت (ALSA)")},
		{"jack_output_capture", QStringLiteral("JACK")},
		{"coreaudio_input_capture", QStringLiteral("مايك / مدخل صوت")},
		{"coreaudio_output_capture", QStringLiteral("صوت الكمبيوتر")},
		{"decklink-input", QStringLiteral("كرت التقاط Blackmagic")},
		{"ndi_source", QStringLiteral("NDI")},
	};
	return names;
}

// Most used first, the rest alphabetically after them.
static const QStringList kPreferredOrder = {
	"browser_source",
	"dshow_input",
	"v4l2_input",
	"av_capture_input",
	"image_source",
	"ffmpeg_source",
	"monitor_capture",
	"xshm_input_v2",
	"xshm_input",
	"pipewire-screen-capture-source",
	"pipewire-desktop-capture-source",
	"window_capture",
	"xcomposite_input",
	"pipewire-window-capture-source",
	"game_capture",
	"text_gdiplus_v3",
	"text_gdiplus_v2",
	"text_gdiplus",
	"text_ft2_source_v2",
	"text_ft2_source",
	"slideshow_v2",
	"slideshow",
	"color_source_v3",
	"color_source",
	"vlc_source",
};

QString SourceTypes::displayName(const char *id)
{
	const QString key = QString::fromUtf8(id);
	if (arabicNames().contains(key))
		return arabicNames().value(key);
	return QT_UTF8(obs_source_get_display_name(id));
}

static QList<SourceType> enumerate(bool audioOnly)
{
	QList<SourceType> preferred, rest;
	QStringList seenNames;
	const char *id = nullptr, *unversioned = nullptr;
	for (size_t i = 0; obs_enum_input_types2(i, &id, &unversioned); i++) {
		const uint32_t f = obs_get_source_output_flags(id);
		if (f & (OBS_SOURCE_DEPRECATED | OBS_SOURCE_CAP_DISABLED | OBS_SOURCE_CAP_OBSOLETE))
			continue;
		const bool isAudioOnly = (f & OBS_SOURCE_AUDIO) && !(f & OBS_SOURCE_VIDEO);
		if (audioOnly != isAudioOnly)
			continue;
		if (strcmp(id, "scene") == 0 || strcmp(id, "group") == 0)
			continue;
		SourceType t{QString::fromUtf8(id), SourceTypes::displayName(id), QString()};
		if (seenNames.contains(t.name))
			continue; // e.g. pipewire desktop + screen capture: keep the first
		seenNames << t.name;
		(kPreferredOrder.contains(t.id) ? preferred : rest).append(t);
	}
	std::sort(preferred.begin(), preferred.end(), [](const SourceType &a, const SourceType &b) {
		return kPreferredOrder.indexOf(a.id) < kPreferredOrder.indexOf(b.id);
	});
	std::sort(rest.begin(), rest.end(), [](const SourceType &a, const SourceType &b) { return a.name < b.name; });
	return preferred + rest;
}

QList<SourceType> SourceTypes::list()
{
	return enumerate(false);
}

QList<SourceType> SourceTypes::audioList()
{
	return enumerate(true);
}

// ---------------------------------------------------------------- dialog

AddSourceDialog::AddSourceDialog(const QString &typeId, QWidget *parent) : QDialog(parent), m_typeId(typeId)
{
	const QString typeName = SourceTypes::displayName(typeId.toUtf8().constData());
	setWindowTitle(QStringLiteral("إضافة: %1").arg(typeName));
	setMinimumWidth(440);
	auto *layout = new QVBoxLayout(this);

	m_new = new QRadioButton(QStringLiteral("إنشاء جديد"));
	m_new->setChecked(true);
	m_name = new QLineEdit(ObsCore::get().uniqueSourceName(typeName));
	m_existing = new QRadioButton(QStringLiteral("إضافة مصدر موجود"));
	m_list = new QListWidget();
	m_visible = new QCheckBox(QStringLiteral("إظهار المصدر"));
	m_visible->setChecked(true);

	struct Ctx {
		QListWidget *list;
		const char *type;
	};
	const QByteArray typeUtf8 = typeId.toUtf8();
	Ctx ctx{m_list, typeUtf8.constData()};
	obs_enum_sources(
		[](void *p, obs_source_t *src) {
			auto *c = static_cast<Ctx *>(p);
			if (strcmp(obs_source_get_id(src), c->type) == 0)
				c->list->addItem(QT_UTF8(obs_source_get_name(src)));
			return true;
		},
		&ctx);

	layout->addWidget(m_new);
	layout->addWidget(m_name);
	layout->addWidget(m_existing);
	layout->addWidget(m_list);
	layout->addWidget(m_visible);
	m_existing->setEnabled(m_list->count() > 0);
	m_list->setEnabled(false);
	if (m_list->count() > 0)
		m_list->setCurrentRow(0);
	connect(m_existing, &QRadioButton::toggled, this, [this](bool on) {
		m_list->setEnabled(on);
		m_name->setEnabled(!on);
	});

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("إضافة"));
	buttons->button(QDialogButtonBox::Ok)->setObjectName("primary");
	buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("إلغاء"));
	connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	layout->addWidget(buttons);
	m_name->selectAll();
	m_name->setFocus();
}

bool AddSourceDialog::createNew() const
{
	return m_new->isChecked();
}

QString AddSourceDialog::newName() const
{
	return m_name->text().trimmed();
}

QString AddSourceDialog::existingName() const
{
	return m_list->currentItem() ? m_list->currentItem()->text() : QString();
}

bool AddSourceDialog::visible() const
{
	return m_visible->isChecked();
}

obs_source_t *AddSourceDialog::run(const QString &typeId, QWidget *parent, bool globalAudio)
{
	ObsCore &core = ObsCore::get();
	const QByteArray id = typeId.toUtf8();

	if (globalAudio) {
		// Global audio (like OBS "Desktop Audio" / "Mic/Aux"): always in the mix.
		obs_source_t *src = core.addGlobalAudio(id.constData(), SourceTypes::displayName(id.constData()));
		if (src)
			(new PropertiesDialog(src, parent))->show();
		return src;
	}

	AddSourceDialog dlg(typeId, parent);
	if (dlg.exec() != QDialog::Accepted)
		return nullptr;

	obs_source_t *src = nullptr;
	if (dlg.createNew()) {
		src = core.addSource(id.constData(), dlg.newName());
		if (src && obs_source_configurable(src)) {
			auto *props = new PropertiesDialog(src, parent);
			props->show();
		}
	} else {
		OBSSourceAutoRelease existing = obs_get_source_by_name(dlg.existingName().toUtf8().constData());
		if (existing) {
			core.addExistingSource(existing);
			src = existing.Get();
		}
	}
	if (src && !dlg.visible()) {
		for (Canvas c : {Canvas::Wide, Canvas::Tall})
			for (obs_sceneitem_t *it : core.items(c))
				if (obs_sceneitem_get_source(it) == src)
					obs_sceneitem_set_visible(it, false);
	}
	return src;
}
