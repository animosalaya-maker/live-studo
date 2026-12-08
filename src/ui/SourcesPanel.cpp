#include "SourcesPanel.h"

#include "AddSourceDialog.h"
#include "FiltersDialog.h"
#include "PropertiesDialog.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QToolButton>
#include <QVBoxLayout>


static QToolButton *toolButton(const QString &text, const QString &tip)
{
	auto *b = new QToolButton();
	b->setText(text);
	b->setToolTip(tip);
	return b;
}

SourcesPanel::SourcesPanel(QWidget *parent) : QFrame(parent)
{
	setObjectName("panel");
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(8, 8, 8, 8);
	auto *title = new QLabel(QStringLiteral("المصادر"));
	title->setObjectName("panelTitle");
	layout->addWidget(title);

	m_list = new QListWidget();
	m_list->setContextMenuPolicy(Qt::CustomContextMenu);
	layout->addWidget(m_list, 1);

	auto *row = new QHBoxLayout();
	auto *add = toolButton(QStringLiteral("＋"), QStringLiteral("إضافة مصدر"));
	add->setPopupMode(QToolButton::InstantPopup);
	auto *addMenu = new QMenu(add);
	add->setMenu(addMenu);
	connect(addMenu, &QMenu::aboutToShow, this, [this, addMenu]() { fillAddMenu(addMenu); });
	auto *remove = toolButton(QStringLiteral("－"), QStringLiteral("حذف المصدر"));
	auto *props = toolButton(QStringLiteral("⚙"), QStringLiteral("الخصائص"));
	auto *filters = toolButton(QStringLiteral("FX"), QStringLiteral("الفلاتر"));
	auto *up = toolButton(QStringLiteral("▲"), QStringLiteral("لفوق"));
	auto *down = toolButton(QStringLiteral("▼"), QStringLiteral("لتحت"));
	for (auto *b : {add, remove, props, filters})
		row->addWidget(b);
	row->addStretch();
	row->addWidget(up);
	row->addWidget(down);
	layout->addLayout(row);

	connect(remove, &QToolButton::clicked, this, &SourcesPanel::removeSelected);
	connect(props, &QToolButton::clicked, this, [this]() { openProperties(selectedSource()); });
	connect(filters, &QToolButton::clicked, this, [this]() { openFilters(selectedSource()); });
	connect(up, &QToolButton::clicked, this, [this]() { move(OBS_ORDER_MOVE_UP); });
	connect(down, &QToolButton::clicked, this, [this]() { move(OBS_ORDER_MOVE_DOWN); });

	connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *cur) {
		if (!m_reloading)
			emit sourceSelected(cur ? cur->data(Qt::UserRole).value<obs_source_t *>() : nullptr);
	});
	connect(m_list, &QListWidget::itemDoubleClicked, this,
		[this](QListWidgetItem *item) { openProperties(item->data(Qt::UserRole).value<obs_source_t *>()); });
	connect(m_list, &QListWidget::itemChanged, this, [this](QListWidgetItem *item) {
		if (m_reloading)
			return;
		const bool on = item->checkState() == Qt::Checked;
		forEachItem(item->data(Qt::UserRole).value<obs_source_t *>(),
			    [on](obs_sceneitem_t *it, Canvas) { obs_sceneitem_set_visible(it, on); });
	});
	connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QListWidgetItem *item = m_list->itemAt(pos);
		showItemMenu(item ? item->data(Qt::UserRole).value<obs_source_t *>() : nullptr, m_list->viewport()->mapToGlobal(pos));
	});

	connect(&ObsCore::get(), &ObsCore::sourcesChanged, this, &SourcesPanel::reload);
	reload();
}

void SourcesPanel::fillAddMenu(QMenu *menu)
{
	menu->clear();
	for (const SourceType &t : SourceTypes::list()) {
		const QString id = t.id;
		menu->addAction(t.name, this, [this, id]() {
			if (obs_source_t *src = AddSourceDialog::run(id, window())) {
				setSelectedSource(src);
				emit sourceSelected(src);
			}
		});
	}
	const QList<SourceType> audio = SourceTypes::audioList();
	if (!audio.isEmpty()) {
		menu->addSection(QStringLiteral("صوت ضمن هالمشهد"));
		for (const SourceType &t : audio) {
			const QString id = t.id;
			menu->addAction(t.name, this, [this, id]() { AddSourceDialog::run(id, window()); });
		}
	}
}

void SourcesPanel::forEachItem(obs_source_t *src, const std::function<void(obs_sceneitem_t *, Canvas)> &fn)
{
	if (!src)
		return;
	for (Canvas c : {Canvas::Wide, Canvas::Tall})
		for (obs_sceneitem_t *it : ObsCore::get().items(c))
			if (obs_sceneitem_get_source(it) == src)
				fn(it, c);
}

void SourcesPanel::reload()
{
	obs_source_t *selected = selectedSource();
	m_reloading = true;
	m_list->clear();
	for (obs_sceneitem_t *it : ObsCore::get().items(Canvas::Wide)) {
		obs_source_t *src = obs_sceneitem_get_source(it);
		QString label = QT_UTF8(obs_source_get_name(src));
		// mark items hidden on one canvas only
		bool tallVisible = false;
		for (obs_sceneitem_t *t : ObsCore::get().items(Canvas::Tall))
			if (obs_sceneitem_get_source(t) == src)
				tallVisible = obs_sceneitem_visible(t);
		const bool wideVisible = obs_sceneitem_visible(it);
		if (wideVisible && !tallVisible)
			label += QStringLiteral("  ·  16:9 فقط");
		else if (!wideVisible && tallVisible)
			label += QStringLiteral("  ·  9:16 فقط");
		if (obs_sceneitem_locked(it))
			label += QStringLiteral("  🔒");
		auto *item = new QListWidgetItem(label);
		item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
		item->setCheckState(wideVisible || tallVisible ? Qt::Checked : Qt::Unchecked);
		item->setData(Qt::UserRole, QVariant::fromValue(src));
		m_list->addItem(item);
		if (src == selected)
			m_list->setCurrentItem(item);
	}
	m_reloading = false;
}

obs_source_t *SourcesPanel::selectedSource() const
{
	QListWidgetItem *item = m_list->currentItem();
	return item ? item->data(Qt::UserRole).value<obs_source_t *>() : nullptr;
}

void SourcesPanel::setSelectedSource(obs_source_t *src)
{
	m_reloading = true;
	m_list->setCurrentItem(nullptr);
	for (int i = 0; i < m_list->count(); i++)
		if (m_list->item(i)->data(Qt::UserRole).value<obs_source_t *>() == src)
			m_list->setCurrentRow(i);
	m_reloading = false;
}

void SourcesPanel::removeSelected()
{
	obs_source_t *src = selectedSource();
	if (!src)
		return;
	if (QMessageBox::question(this, QStringLiteral("حذف المصدر"),
				  QStringLiteral("أكيد بدك تحذف «%1» من هالمشهد؟").arg(QT_UTF8(obs_source_get_name(src)))) !=
	    QMessageBox::Yes)
		return;
	for (obs_sceneitem_t *it : ObsCore::get().items(Canvas::Wide))
		if (obs_sceneitem_get_source(it) == src) {
			ObsCore::get().removeSceneItem(it);
			break;
		}
	emit sourceSelected(nullptr);
}

void SourcesPanel::openProperties(obs_source_t *src)
{
	if (src && obs_source_configurable(src))
		(new PropertiesDialog(src, window()))->show();
}

void SourcesPanel::openFilters(obs_source_t *src)
{
	if (src)
		(new FiltersDialog(src, window()))->show();
}

void SourcesPanel::move(obs_order_movement dir)
{
	obs_source_t *src = selectedSource();
	forEachItem(src, [dir](obs_sceneitem_t *it, Canvas) { obs_sceneitem_set_order(it, dir); });
}

void SourcesPanel::showItemMenu(obs_source_t *src, const QPoint &globalPos)
{
	QMenu menu(this);
	QMenu *addMenu = menu.addMenu(QStringLiteral("＋ إضافة مصدر"));
	fillAddMenu(addMenu);
	if (src) {
		menu.addSeparator();
		menu.addAction(QStringLiteral("الخصائص…"), this, [this, src]() { openProperties(src); });
		menu.addAction(QStringLiteral("الفلاتر…"), this, [this, src]() { openFilters(src); });
		menu.addAction(QStringLiteral("إعادة تسمية…"), this, [this, src]() {
			bool ok = false;
			const QString name = QInputDialog::getText(this, QStringLiteral("إعادة تسمية"), QStringLiteral("الاسم"),
								   QLineEdit::Normal, QT_UTF8(obs_source_get_name(src)), &ok);
			if (ok && !name.trimmed().isEmpty()) {
				OBSSourceAutoRelease existing = obs_get_source_by_name(name.trimmed().toUtf8().constData());
				if (existing && existing.Get() != src) {
					QMessageBox::warning(this, QStringLiteral("إعادة تسمية"), QStringLiteral("في مصدر بنفس الاسم."));
					return;
				}
				obs_source_set_name(src, name.trimmed().toUtf8().constData());
				reload();
			}
		});

		QMenu *transform = menu.addMenu(QStringLiteral("التحجيم والمكان"));
		transform->addAction(QStringLiteral("ملاءمة الشاشة"), this, [this, src]() {
			forEachItem(src, [](obs_sceneitem_t *it, Canvas c) { ObsCore::get().fitItem(it, c, false); });
		});
		transform->addAction(QStringLiteral("تمديد لكامل الشاشة"), this, [this, src]() {
			forEachItem(src, [](obs_sceneitem_t *it, Canvas c) { ObsCore::get().fitItem(it, c, true); });
		});
		transform->addAction(QStringLiteral("توسيط"), this, [this, src]() {
			forEachItem(src, [](obs_sceneitem_t *it, Canvas c) {
				const CanvasSize sz = ObsCore::get().canvasSize(c);
				vec2 bounds;
				obs_sceneitem_get_bounds(it, &bounds);
				if (obs_sceneitem_get_bounds_type(it) == OBS_BOUNDS_NONE) {
					vec2 scale;
					obs_sceneitem_get_scale(it, &scale);
					obs_source_t *s = obs_sceneitem_get_source(it);
					vec2_set(&bounds, obs_source_get_width(s) * scale.x, obs_source_get_height(s) * scale.y);
				}
				vec2 pos;
				vec2_set(&pos, (float(sz.baseW) - bounds.x) / 2.0f, (float(sz.baseH) - bounds.y) / 2.0f);
				obs_sceneitem_set_alignment(it, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
				obs_sceneitem_set_pos(it, &pos);
			});
		});
		transform->addAction(QStringLiteral("قلب أفقي"), this, [this, src]() {
			forEachItem(src, [](obs_sceneitem_t *it, Canvas) {
				vec2 scale;
				obs_sceneitem_get_scale(it, &scale);
				scale.x = -scale.x;
				obs_sceneitem_set_scale(it, &scale);
			});
		});

		QMenu *canvasMenu = menu.addMenu(QStringLiteral("الظهور بالشاشات"));
		for (Canvas c : {Canvas::Wide, Canvas::Tall}) {
			bool visible = false;
			obs_sceneitem_t *found = nullptr;
			for (obs_sceneitem_t *it : ObsCore::get().items(c))
				if (obs_sceneitem_get_source(it) == src) {
					found = it;
					visible = obs_sceneitem_visible(it);
				}
			QAction *a = canvasMenu->addAction(c == Canvas::Wide ? QStringLiteral("الشاشة العريضة 16:9")
									      : QStringLiteral("الشاشة الطولية 9:16"));
			a->setCheckable(true);
			a->setChecked(visible);
			a->setEnabled(found != nullptr);
			connect(a, &QAction::toggled, this, [found](bool on) { obs_sceneitem_set_visible(found, on); });
		}

		bool locked = false;
		forEachItem(src, [&locked](obs_sceneitem_t *it, Canvas c) {
			if (c == Canvas::Wide)
				locked = obs_sceneitem_locked(it);
		});
		QAction *lock = menu.addAction(QStringLiteral("قفل المكان"));
		lock->setCheckable(true);
		lock->setChecked(locked);
		connect(lock, &QAction::toggled, this, [this, src](bool on) {
			forEachItem(src, [on](obs_sceneitem_t *it, Canvas) { obs_sceneitem_set_locked(it, on); });
			reload();
		});

		menu.addSeparator();
		menu.addAction(QStringLiteral("حذف"), this, [this, src]() {
			setSelectedSource(src);
			removeSelected();
		});
	}
	menu.exec(globalPos);
}
