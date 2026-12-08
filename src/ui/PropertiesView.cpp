#include "PropertiesView.h"

#include "Theme.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFontDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

PropertiesView::PropertiesView(obs_data_t *settings, PropsFn props, UpdateFn update, QWidget *parent)
	: QScrollArea(parent), m_settings(settings), m_propsFn(std::move(props)), m_update(std::move(update))
{
	setWidgetResizable(true);
	setFrameShape(QFrame::NoFrame);
	rebuild();
}

PropertiesView::~PropertiesView()
{
	obs_properties_destroy(m_props);
}

PropertiesView *PropertiesView::forSource(obs_source_t *src, QWidget *parent)
{
	OBSDataAutoRelease settings = obs_source_get_settings(src);
	OBSSource ref(src);
	return new PropertiesView(
		settings, [ref]() { return obs_source_properties(ref); }, [ref](obs_data_t *s) { obs_source_update(ref, s); },
		parent);
}

bool PropertiesView::deferred() const
{
	return m_props && (obs_properties_get_flags(m_props) & OBS_PROPERTIES_DEFER_UPDATE);
}

void PropertiesView::apply()
{
	if (m_update)
		m_update(m_settings);
}

void PropertiesView::scheduleRebuild()
{
	if (m_rebuildQueued)
		return;
	m_rebuildQueued = true;
	QTimer::singleShot(0, this, [this]() {
		m_rebuildQueued = false;
		rebuild();
	});
}

void PropertiesView::rebuild()
{
	m_scrollPos = verticalScrollBar()->value();
	obs_properties_destroy(m_props);
	m_props = m_propsFn ? m_propsFn() : nullptr;

	auto *content = new QWidget();
	auto *form = new QFormLayout(content);
	form->setLabelAlignment(Qt::AlignLeading | Qt::AlignVCenter);
	form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
	form->setContentsMargins(4, 4, 4, 4);
	form->setVerticalSpacing(10);

	if (m_props) {
		for (obs_property_t *p = obs_properties_first(m_props); p; obs_property_next(&p))
			addProperty(p, form);
	}
	if (form->rowCount() == 0)
		form->addRow(new QLabel(QStringLiteral("ما في إعدادات لهالعنصر.")));

	setWidget(content);
	QTimer::singleShot(0, this, [this]() { verticalScrollBar()->setValue(m_scrollPos); });
}

void PropertiesView::modified(obs_property_t *p)
{
	if (!deferred() && m_update)
		m_update(m_settings);
	if (obs_property_modified(p, m_settings))
		scheduleRebuild();
	emit changed();
}

static QString utf8(const char *s)
{
	return QString::fromUtf8(s ? s : "");
}

void PropertiesView::addProperty(obs_property_t *p, QFormLayout *form)
{
	if (!obs_property_visible(p))
		return;
	const char *name = obs_property_name(p);
	const QString label = utf8(obs_property_description(p));
	const QString tip = utf8(obs_property_long_description(p));
	QWidget *w = nullptr;
	bool fullRow = false;

	switch (obs_property_get_type(p)) {
	case OBS_PROPERTY_BOOL: {
		auto *cb = new QCheckBox(label);
		cb->setChecked(obs_data_get_bool(m_settings, name));
		connect(cb, &QCheckBox::toggled, this, [this, p, name](bool on) {
			obs_data_set_bool(m_settings, name, on);
			modified(p);
		});
		w = cb;
		fullRow = true;
		break;
	}
	case OBS_PROPERTY_INT: {
		const int mn = obs_property_int_min(p), mx = obs_property_int_max(p), step = obs_property_int_step(p);
		const int val = int(obs_data_get_int(m_settings, name));
		auto *spin = new QSpinBox();
		spin->setRange(mn, mx);
		spin->setSingleStep(std::max(step, 1));
		spin->setValue(val);
		spin->setSuffix(utf8(obs_property_int_suffix(p)));
		connect(spin, qOverload<int>(&QSpinBox::valueChanged), this, [this, p, name](int v) {
			obs_data_set_int(m_settings, name, v);
			modified(p);
		});
		if (obs_property_int_type(p) == OBS_NUMBER_SLIDER) {
			auto *box = new QWidget();
			auto *h = new QHBoxLayout(box);
			h->setContentsMargins(0, 0, 0, 0);
			auto *slider = new QSlider(Qt::Horizontal);
			slider->setLayoutDirection(Qt::LeftToRight); // Qt fills the wrong side of a right-to-left slider
			slider->setRange(mn, mx);
			slider->setSingleStep(std::max(step, 1));
			slider->setValue(val);
			connect(slider, &QSlider::valueChanged, spin, &QSpinBox::setValue);
			connect(spin, qOverload<int>(&QSpinBox::valueChanged), slider, &QSlider::setValue);
			h->addWidget(slider, 1);
			h->addWidget(spin);
			w = box;
		} else {
			w = spin;
		}
		break;
	}
	case OBS_PROPERTY_FLOAT: {
		const double mn = obs_property_float_min(p), mx = obs_property_float_max(p), step = obs_property_float_step(p);
		auto *spin = new QDoubleSpinBox();
		spin->setRange(mn, mx);
		spin->setSingleStep(step > 0 ? step : 0.1);
		spin->setDecimals(step >= 1 ? 0 : step >= 0.1 ? 1 : step >= 0.01 ? 2 : 3);
		spin->setValue(obs_data_get_double(m_settings, name));
		spin->setSuffix(utf8(obs_property_float_suffix(p)));
		connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged), this, [this, p, name](double v) {
			obs_data_set_double(m_settings, name, v);
			modified(p);
		});
		if (obs_property_float_type(p) == OBS_NUMBER_SLIDER) {
			auto *box = new QWidget();
			auto *h = new QHBoxLayout(box);
			h->setContentsMargins(0, 0, 0, 0);
			auto *slider = new QSlider(Qt::Horizontal);
			slider->setLayoutDirection(Qt::LeftToRight); // Qt fills the wrong side of a right-to-left slider
			const double s = step > 0 ? step : 0.01;
			slider->setRange(int(mn / s), int(mx / s));
			slider->setValue(int(spin->value() / s));
			connect(slider, &QSlider::valueChanged, spin, [spin, s](int v) { spin->setValue(v * s); });
			connect(spin, qOverload<double>(&QDoubleSpinBox::valueChanged), slider, [slider, s](double v) {
				const QSignalBlocker b(slider);
				slider->setValue(int(v / s));
			});
			h->addWidget(slider, 1);
			h->addWidget(spin);
			w = box;
		} else {
			w = spin;
		}
		break;
	}
	case OBS_PROPERTY_TEXT: {
		const obs_text_type tt = obs_property_text_type(p);
		if (tt == OBS_TEXT_INFO) {
			auto *l = new QLabel(utf8(obs_data_get_string(m_settings, name)).isEmpty() ? label
												  : utf8(obs_data_get_string(m_settings, name)));
			l->setWordWrap(true);
			l->setObjectName("hint");
			l->setTextFormat(Qt::RichText);
			l->setOpenExternalLinks(true);
			w = l;
			fullRow = true;
		} else if (tt == OBS_TEXT_MULTILINE) {
			auto *edit = new QPlainTextEdit(utf8(obs_data_get_string(m_settings, name)));
			edit->setMinimumHeight(90);
			connect(edit, &QPlainTextEdit::textChanged, this, [this, p, name, edit]() {
				obs_data_set_string(m_settings, name, edit->toPlainText().toUtf8().constData());
				modified(p);
			});
			w = edit;
		} else {
			auto *edit = new QLineEdit(utf8(obs_data_get_string(m_settings, name)));
			if (tt == OBS_TEXT_PASSWORD)
				edit->setEchoMode(QLineEdit::Password);
			connect(edit, &QLineEdit::textEdited, this, [this, p, name](const QString &t) {
				obs_data_set_string(m_settings, name, t.toUtf8().constData());
				modified(p);
			});
			w = edit;
		}
		break;
	}
	case OBS_PROPERTY_PATH:
		w = makePath(p);
		break;
	case OBS_PROPERTY_LIST:
		w = makeList(p);
		break;
	case OBS_PROPERTY_COLOR:
		w = makeColor(p, false);
		break;
	case OBS_PROPERTY_COLOR_ALPHA:
		w = makeColor(p, true);
		break;
	case OBS_PROPERTY_FONT:
		w = makeFont(p);
		break;
	case OBS_PROPERTY_EDITABLE_LIST:
		w = makeEditableList(p);
		break;
	case OBS_PROPERTY_BUTTON: {
		auto *btn = new QPushButton(label);
		connect(btn, &QPushButton::clicked, this, [this, p]() {
			if (obs_property_button_clicked(p, nullptr))
				scheduleRebuild();
		});
		w = btn;
		fullRow = true;
		break;
	}
	case OBS_PROPERTY_GROUP: {
		auto *box = new QGroupBox(label);
		obs_properties_t *group = obs_property_group_content(p);
		auto *inner = new QFormLayout(box);
		inner->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
		if (obs_property_group_type(p) == OBS_GROUP_CHECKABLE) {
			box->setCheckable(true);
			box->setChecked(obs_data_get_bool(m_settings, name));
			connect(box, &QGroupBox::toggled, this, [this, p, name](bool on) {
				obs_data_set_bool(m_settings, name, on);
				modified(p);
			});
		}
		for (obs_property_t *c = obs_properties_first(group); c; obs_property_next(&c))
			addProperty(c, inner);
		w = box;
		fullRow = true;
		break;
	}
	default:
		return; // frame rate and other rare types: not shown
	}

	if (!w)
		return;
	w->setEnabled(obs_property_enabled(p));
	if (!tip.isEmpty())
		w->setToolTip(tip);
	if (fullRow)
		form->addRow(w);
	else
		form->addRow(label, w);
}

QWidget *PropertiesView::makeList(obs_property_t *p)
{
	const char *name = obs_property_name(p);
	const obs_combo_format fmt = obs_property_list_format(p);
	auto *combo = new QComboBox();
	combo->setEditable(obs_property_list_type(p) == OBS_COMBO_TYPE_EDITABLE);
	const size_t count = obs_property_list_item_count(p);
	int current = -1;
	for (size_t i = 0; i < count; i++) {
		const QString text = utf8(obs_property_list_item_name(p, i));
		QVariant v;
		bool match = false;
		if (fmt == OBS_COMBO_FORMAT_INT) {
			const long long iv = obs_property_list_item_int(p, i);
			v = iv;
			match = obs_data_get_int(m_settings, name) == iv;
		} else if (fmt == OBS_COMBO_FORMAT_FLOAT) {
			const double dv = obs_property_list_item_float(p, i);
			v = dv;
			match = obs_data_get_double(m_settings, name) == dv;
		} else if (fmt == OBS_COMBO_FORMAT_BOOL) {
			const bool bv = obs_property_list_item_bool(p, i);
			v = bv;
			match = obs_data_get_bool(m_settings, name) == bv;
		} else {
			const QString sv = utf8(obs_property_list_item_string(p, i));
			v = sv;
			match = utf8(obs_data_get_string(m_settings, name)) == sv;
		}
		combo->addItem(text, v);
		if (obs_property_list_item_disabled(p, i)) {
			if (auto *model = qobject_cast<QStandardItemModel *>(combo->model()))
				if (QStandardItem *si = model->item(combo->count() - 1))
					si->setEnabled(false);
		}
		if (match && current < 0)
			current = int(i);
	}
	if (combo->isEditable())
		combo->setEditText(utf8(obs_data_get_string(m_settings, name)));
	else
		combo->setCurrentIndex(current);

	auto commit = [this, p, name, fmt, combo]() {
		const QVariant v = combo->currentData();
		if (fmt == OBS_COMBO_FORMAT_INT)
			obs_data_set_int(m_settings, name, v.toLongLong());
		else if (fmt == OBS_COMBO_FORMAT_FLOAT)
			obs_data_set_double(m_settings, name, v.toDouble());
		else if (fmt == OBS_COMBO_FORMAT_BOOL)
			obs_data_set_bool(m_settings, name, v.toBool());
		else
			obs_data_set_string(m_settings, name,
					    (combo->isEditable() && !v.isValid() ? combo->currentText() : v.toString()).toUtf8().constData());
		modified(p);
	};
	connect(combo, qOverload<int>(&QComboBox::activated), this, commit);
	if (combo->isEditable())
		connect(combo->lineEdit(), &QLineEdit::editingFinished, this, [this, p, name, combo]() {
			obs_data_set_string(m_settings, name, combo->currentText().toUtf8().constData());
			modified(p);
		});
	return combo;
}

QWidget *PropertiesView::makePath(obs_property_t *p)
{
	const char *name = obs_property_name(p);
	auto *box = new QWidget();
	auto *h = new QHBoxLayout(box);
	h->setContentsMargins(0, 0, 0, 0);
	auto *edit = new QLineEdit(utf8(obs_data_get_string(m_settings, name)));
	edit->setLayoutDirection(Qt::LeftToRight);
	auto *browse = new QPushButton(QStringLiteral("تصفّح…"));
	h->addWidget(edit, 1);
	h->addWidget(browse);
	connect(edit, &QLineEdit::editingFinished, this, [this, p, name, edit]() {
		obs_data_set_string(m_settings, name, edit->text().toUtf8().constData());
		modified(p);
	});
	connect(browse, &QPushButton::clicked, this, [this, p, name, edit]() {
		const QString filter = utf8(obs_property_path_filter(p));
		const QString def = edit->text().isEmpty() ? utf8(obs_property_path_default_path(p)) : edit->text();
		QString path;
		switch (obs_property_path_type(p)) {
		case OBS_PATH_DIRECTORY:
			path = QFileDialog::getExistingDirectory(this, QString(), def);
			break;
		case OBS_PATH_FILE_SAVE:
			path = QFileDialog::getSaveFileName(this, QString(), def, filter);
			break;
		default:
			path = QFileDialog::getOpenFileName(this, QString(), def, filter);
			break;
		}
		if (path.isEmpty())
			return;
		edit->setText(path);
		obs_data_set_string(m_settings, name, path.toUtf8().constData());
		modified(p);
	});
	return box;
}

// libobs stores colours as 0xAABBGGRR
static QColor fromObsColor(long long v)
{
	return QColor(int(v & 0xff), int((v >> 8) & 0xff), int((v >> 16) & 0xff), int((v >> 24) & 0xff));
}

static long long toObsColor(const QColor &c)
{
	return (long long)(uint32_t(c.alpha()) << 24 | uint32_t(c.blue()) << 16 | uint32_t(c.green()) << 8 | uint32_t(c.red()));
}

static void paintSwatch(QPushButton *btn, const QColor &c)
{
	btn->setText(c.name(QColor::HexArgb).toUpper());
	btn->setStyleSheet(QStringLiteral("QPushButton{background:%1;color:%2;border:1px solid %3;}")
				   .arg(c.name(QColor::HexRgb), c.lightness() > 128 ? "#000" : "#fff", Theme::current().line.name()));
}

QWidget *PropertiesView::makeColor(obs_property_t *p, bool alpha)
{
	const char *name = obs_property_name(p);
	auto *btn = new QPushButton();
	QColor c = fromObsColor(obs_data_get_int(m_settings, name));
	if (!alpha)
		c.setAlpha(255);
	paintSwatch(btn, c);
	connect(btn, &QPushButton::clicked, this, [this, p, name, btn, alpha]() {
		QColor cur = fromObsColor(obs_data_get_int(m_settings, name));
		if (!alpha)
			cur.setAlpha(255);
		const QColor picked = QColorDialog::getColor(cur, this, QString(),
							     alpha ? QColorDialog::ShowAlphaChannel : QColorDialog::ColorDialogOptions());
		if (!picked.isValid())
			return;
		QColor v = picked;
		if (!alpha)
			v.setAlpha(255);
		paintSwatch(btn, v);
		obs_data_set_int(m_settings, name, toObsColor(v));
		modified(p);
	});
	return btn;
}

QWidget *PropertiesView::makeFont(obs_property_t *p)
{
	const char *name = obs_property_name(p);
	auto *btn = new QPushButton();
	auto describe = [this, name, btn]() {
		OBSDataAutoRelease font = obs_data_get_obj(m_settings, name);
		btn->setText(QStringLiteral("%1 %2").arg(utf8(obs_data_get_string(font, "face"))).arg(obs_data_get_int(font, "size")));
	};
	describe();
	connect(btn, &QPushButton::clicked, this, [this, p, name, describe]() {
		OBSDataAutoRelease font = obs_data_get_obj(m_settings, name);
		QFont f(utf8(obs_data_get_string(font, "face")));
		f.setStyleName(utf8(obs_data_get_string(font, "style")));
		f.setPointSize(std::max(1, int(obs_data_get_int(font, "size"))));
		const int flags = int(obs_data_get_int(font, "flags"));
		f.setBold(flags & OBS_FONT_BOLD);
		f.setItalic(flags & OBS_FONT_ITALIC);
		f.setUnderline(flags & OBS_FONT_UNDERLINE);
		f.setStrikeOut(flags & OBS_FONT_STRIKEOUT);
		bool ok = false;
		const QFont picked = QFontDialog::getFont(&ok, f, this);
		if (!ok)
			return;
		OBSDataAutoRelease out = obs_data_create();
		obs_data_set_string(out, "face", picked.family().toUtf8().constData());
		obs_data_set_string(out, "style", picked.styleName().toUtf8().constData());
		obs_data_set_int(out, "size", picked.pointSize());
		obs_data_set_int(out, "flags",
				 (picked.bold() ? OBS_FONT_BOLD : 0) | (picked.italic() ? OBS_FONT_ITALIC : 0) |
					 (picked.underline() ? OBS_FONT_UNDERLINE : 0) | (picked.strikeOut() ? OBS_FONT_STRIKEOUT : 0));
		obs_data_set_obj(m_settings, name, out);
		describe();
		modified(p);
	});
	return btn;
}

QWidget *PropertiesView::makeEditableList(obs_property_t *p)
{
	const char *name = obs_property_name(p);
	auto *box = new QWidget();
	auto *v = new QVBoxLayout(box);
	v->setContentsMargins(0, 0, 0, 0);
	auto *list = new QListWidget();
	list->setMinimumHeight(100);
	OBSDataArrayAutoRelease arr = obs_data_get_array(m_settings, name);
	for (size_t i = 0, n = obs_data_array_count(arr); i < n; i++) {
		OBSDataAutoRelease item = obs_data_array_item(arr, i);
		list->addItem(utf8(obs_data_get_string(item, "value")));
	}
	auto *row = new QHBoxLayout();
	auto *add = new QPushButton(QStringLiteral("إضافة"));
	auto *remove = new QPushButton(QStringLiteral("حذف"));
	row->addWidget(add);
	row->addWidget(remove);
	row->addStretch();
	v->addWidget(list);
	v->addLayout(row);

	auto save = [this, p, name, list]() {
		OBSDataArrayAutoRelease out = obs_data_array_create();
		for (int i = 0; i < list->count(); i++) {
			OBSDataAutoRelease item = obs_data_create();
			obs_data_set_string(item, "value", list->item(i)->text().toUtf8().constData());
			obs_data_set_bool(item, "selected", false);
			obs_data_set_bool(item, "hidden", false);
			obs_data_array_push_back(out, item);
		}
		obs_data_set_array(m_settings, name, out);
		modified(p);
	};
	connect(add, &QPushButton::clicked, this, [this, p, list, save]() {
		QStringList paths;
		const obs_editable_list_type t = obs_property_editable_list_type(p);
		if (t == OBS_EDITABLE_LIST_TYPE_FILES || t == OBS_EDITABLE_LIST_TYPE_FILES_AND_URLS) {
			paths = QFileDialog::getOpenFileNames(this, QString(), utf8(obs_property_editable_list_default_path(p)),
							      utf8(obs_property_editable_list_filter(p)));
		} else {
			bool ok = false;
			const QString t2 = QInputDialog::getText(this, QString(), QString(), QLineEdit::Normal, QString(), &ok);
			if (ok && !t2.isEmpty())
				paths << t2;
		}
		if (paths.isEmpty())
			return;
		list->addItems(paths);
		save();
	});
	connect(remove, &QPushButton::clicked, this, [list, save]() {
		delete list->currentItem();
		save();
	});
	return box;
}
