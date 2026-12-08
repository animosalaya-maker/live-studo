#include "FiltersDialog.h"

#include "PreviewWidget.h"
#include "PropertiesView.h"
#include "Theme.h"

#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <vector>

QString FiltersDialog::filterDisplayName(const char *id)
{
	static const QHash<QString, QString> names = {
		{"noise_suppress_filter_v2", QStringLiteral("إزالة الضجيج")},
		{"noise_suppress_filter", QStringLiteral("إزالة الضجيج")},
		{"noise_gate_filter", QStringLiteral("بوابة الضجيج")},
		{"compressor_filter", QStringLiteral("ضاغط الصوت")},
		{"limiter_filter", QStringLiteral("محدِّد الصوت")},
		{"expander_filter", QStringLiteral("موسِّع / بوابة")},
		{"upward_compressor_filter", QStringLiteral("ضاغط تصاعدي")},
		{"gain_filter", QStringLiteral("تكبير الصوت")},
		{"basic_eq_filter", QStringLiteral("معادل 3 نطاقات")},
		{"invert_polarity_filter", QStringLiteral("عكس القطبية")},
		{"async_delay_filter", QStringLiteral("تأخير الفيديو")},
		{"vst_filter", QStringLiteral("إضافة VST")},
		{"color_filter_v2", QStringLiteral("تصحيح الألوان")},
		{"chroma_key_filter_v2", QStringLiteral("الشاشة الخضراء (Chroma Key)")},
		{"color_key_filter_v2", QStringLiteral("مفتاح اللون")},
		{"luma_key_filter_v2", QStringLiteral("مفتاح الإضاءة")},
		{"crop_filter", QStringLiteral("قص / حواف")},
		{"mask_filter_v2", QStringLiteral("قناع صورة")},
		{"sharpness_filter_v2", QStringLiteral("حدّة")},
		{"scroll_filter", QStringLiteral("تمرير")},
		{"scale_filter", QStringLiteral("تحجيم / نسبة العرض")},
		{"gpu_delay", QStringLiteral("تأخير العرض")},
		{"hdr_tonemap_filter", QStringLiteral("HDR Tone Mapping")},
		{"nvidia_greenscreen_filter", QStringLiteral("إزالة الخلفية (NVIDIA)")},
		{"nvidia_audiofx_filter", QStringLiteral("تنقية الصوت (NVIDIA)")},
	};
	const QString key = QString::fromUtf8(id);
	if (names.contains(key))
		return names.value(key);
	return QT_UTF8(obs_source_get_display_name(id));
}

FiltersDialog::FiltersDialog(obs_source_t *source, QWidget *parent) : QDialog(parent), m_source(source)
{
	setWindowTitle(QStringLiteral("فلاتر: %1").arg(QT_UTF8(obs_source_get_name(source))));
	resize(900, 620);
	setAttribute(Qt::WA_DeleteOnClose);

	auto *layout = new QVBoxLayout(this);
	auto *split = new QSplitter(Qt::Horizontal);

	// filter list + buttons
	auto *left = new QWidget();
	auto *lv = new QVBoxLayout(left);
	lv->setContentsMargins(0, 0, 0, 0);
	auto *title = new QLabel(QStringLiteral("الفلاتر"));
	title->setObjectName("panelTitle");
	lv->addWidget(title);
	m_list = new QListWidget();
	lv->addWidget(m_list, 1);
	auto *row = new QHBoxLayout();
	auto *add = Theme::iconButton("plus", QStringLiteral("إضافة فلتر"));
	add->setPopupMode(QToolButton::InstantPopup);
	auto *menu = new QMenu(add);
	add->setMenu(menu);
	auto *remove = Theme::iconButton("minus", QStringLiteral("حذف الفلتر"));
	auto *up = Theme::iconButton("up", QStringLiteral("لفوق"));
	auto *down = Theme::iconButton("down", QStringLiteral("لتحت"));
	row->addWidget(add);
	row->addWidget(remove);
	row->addStretch();
	row->addWidget(up);
	row->addWidget(down);
	lv->addLayout(row);
	split->addWidget(left);

	// properties (+ preview for video sources)
	auto *right = new QWidget();
	auto *rv = new QVBoxLayout(right);
	rv->setContentsMargins(0, 0, 0, 0);
	if (obs_source_get_output_flags(source) & OBS_SOURCE_VIDEO) {
		auto *preview = new PreviewWidget(source);
		preview->setMinimumHeight(220);
		rv->addWidget(preview, 1);
	}
	m_propsBox = new QVBoxLayout();
	rv->addLayout(m_propsBox, 1);
	split->addWidget(right);
	split->setStretchFactor(1, 1);
	split->setSizes({260, 640});
	layout->addWidget(split, 1);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close);
	buttons->button(QDialogButtonBox::Close)->setText(QStringLiteral("إغلاق"));
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::close);
	layout->addWidget(buttons);

	// The add menu lists filters that fit this source.
	const uint32_t srcFlags = obs_source_get_output_flags(source);
	const bool audio = srcFlags & OBS_SOURCE_AUDIO;
	const bool video = srcFlags & OBS_SOURCE_VIDEO;
	connect(menu, &QMenu::aboutToShow, this, [this, menu, audio, video]() {
		menu->clear();
		const char *id = nullptr;
		std::vector<std::pair<QString, QString>> audioItems, videoItems;
		for (size_t i = 0; obs_enum_filter_types(i, &id); i++) {
			const uint32_t f = obs_get_source_output_flags(id);
			if (f & (OBS_SOURCE_DEPRECATED | OBS_SOURCE_CAP_DISABLED))
				continue;
			const bool isAudio = f & OBS_SOURCE_AUDIO;
			const bool isVideo = f & OBS_SOURCE_VIDEO;
			if (isAudio && audio)
				audioItems.push_back({filterDisplayName(id), QString::fromUtf8(id)});
			else if (isVideo && video && !isAudio)
				videoItems.push_back({filterDisplayName(id), QString::fromUtf8(id)});
		}
		auto addAll = [this, menu](std::vector<std::pair<QString, QString>> &items, const QString &header) {
			if (items.empty())
				return;
			std::sort(items.begin(), items.end());
			menu->addSection(header);
			for (const auto &it : items) {
				const QByteArray typeId = it.second.toUtf8();
				menu->addAction(it.first, this, [this, typeId]() { addFilter(typeId.constData()); });
			}
		};
		addAll(audioItems, QStringLiteral("فلاتر الصوت"));
		addAll(videoItems, QStringLiteral("فلاتر الصورة"));
	});

	connect(m_list, &QListWidget::currentRowChanged, this, &FiltersDialog::showFilter);
	connect(m_list, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
		obs_source_t *f = filterAt(m_list->row(item));
		if (!f)
			return;
		obs_source_set_enabled(f, item->checkState() == Qt::Checked);
	});
	connect(m_list, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
		obs_source_t *f = filterAt(m_list->row(item));
		bool ok = false;
		const QString name = QInputDialog::getText(this, QStringLiteral("إعادة تسمية"), QStringLiteral("الاسم"),
							   QLineEdit::Normal, QT_UTF8(obs_source_get_name(f)), &ok);
		if (ok && !name.trimmed().isEmpty()) {
			obs_source_set_name(f, name.trimmed().toUtf8().constData());
			reload(m_list->row(item));
		}
	});
	connect(remove, &QToolButton::clicked, this, [this]() {
		const int row = m_list->currentRow();
		if (obs_source_t *f = filterAt(row)) {
			obs_source_filter_remove(m_source, f);
			reload(std::max(0, row - 1));
		}
	});
	connect(up, &QToolButton::clicked, this, [this]() {
		const int row = m_list->currentRow();
		if (obs_source_t *f = filterAt(row); f && row > 0) {
			obs_source_filter_set_order(m_source, f, OBS_ORDER_MOVE_UP);
			reload(row - 1);
		}
	});
	connect(down, &QToolButton::clicked, this, [this]() {
		const int row = m_list->currentRow();
		if (obs_source_t *f = filterAt(row); f && row < m_list->count() - 1) {
			obs_source_filter_set_order(m_source, f, OBS_ORDER_MOVE_DOWN);
			reload(row + 1);
		}
	});

	reload(0);
}

obs_source_t *FiltersDialog::filterAt(int row) const
{
	if (row < 0)
		return nullptr;
	std::vector<obs_source_t *> filters;
	obs_source_enum_filters(
		m_source, [](obs_source_t *, obs_source_t *f, void *p) { static_cast<std::vector<obs_source_t *> *>(p)->push_back(f); },
		&filters);
	return row < int(filters.size()) ? filters[size_t(row)] : nullptr;
}

void FiltersDialog::reload(int select)
{
	const QSignalBlocker b(m_list);
	m_list->clear();
	obs_source_enum_filters(
		m_source,
		[](obs_source_t *, obs_source_t *f, void *p) {
			auto *list = static_cast<QListWidget *>(p);
			auto *item = new QListWidgetItem(QT_UTF8(obs_source_get_name(f)));
			item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
			item->setCheckState(obs_source_enabled(f) ? Qt::Checked : Qt::Unchecked);
			list->addItem(item);
		},
		m_list);
	const int row = std::min(select, m_list->count() - 1);
	m_list->setCurrentRow(row);
	showFilter(row);
}

void FiltersDialog::showFilter(int row)
{
	delete m_props;
	m_props = nullptr;
	obs_source_t *f = filterAt(row);
	if (!f) {
		auto *hint = new QLabel(QStringLiteral("ما في فلاتر. اضغط «+» تحت القائمة لتضيف فلتر (مثلاً إزالة الضجيج للمايك)."));
		hint->setObjectName("hint");
		hint->setWordWrap(true);
		hint->setAlignment(Qt::AlignCenter);
		m_props = hint;
	} else {
		m_props = PropertiesView::forSource(f);
	}
	m_propsBox->addWidget(m_props);
}

void FiltersDialog::addFilter(const char *id)
{
	QString base = filterDisplayName(id);
	QString name = base;
	for (int n = 2;; n++) {
		OBSSourceAutoRelease existing = obs_source_get_filter_by_name(m_source, name.toUtf8().constData());
		if (!existing)
			break;
		name = base + ' ' + QString::number(n);
	}
	OBSSourceAutoRelease filter = obs_source_create(id, name.toUtf8().constData(), nullptr, nullptr);
	if (!filter)
		return;
	obs_source_filter_add(m_source, filter);
	reload(m_list->count());
}
