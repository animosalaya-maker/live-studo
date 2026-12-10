#include "SourcesPanel.h"

#include "AddSourceDialog.h"
#include "FiltersDialog.h"
#include "PropertiesDialog.h"
#include "Theme.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <algorithm>
#include <QMenu>
#include <QMessageBox>
#include <QToolButton>
#include <QVBoxLayout>



SourcesPanel::SourcesPanel(QWidget *parent) : QFrame(parent)
{
	setObjectName("panel");
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(12, 12, 12, 12);
	auto *title = new QLabel(QStringLiteral("المصادر"));
	title->setObjectName("panelTitle");
	layout->addWidget(title);

	m_list = new QListWidget();
	m_list->setContextMenuPolicy(Qt::CustomContextMenu);
	// drag a source up or down: higher in the list = in front in the picture
	m_list->setDragDropMode(QAbstractItemView::InternalMove);
	m_list->setDefaultDropAction(Qt::MoveAction);
	m_list->setToolTip(QStringLiteral("اسحب المصدر لفوق ليطلع قدّام، أو لتحت ليصير ورا."));
	connect(m_list->model(), &QAbstractItemModel::rowsMoved, this, [this]() {
		if (!m_reloading)
			QMetaObject::invokeMethod(this, [this]() { applyListOrder(); }, Qt::QueuedConnection);
	});
	layout->addWidget(m_list, 1);

	auto *row = new QHBoxLayout();
	auto *add = Theme::iconButton("plus", QStringLiteral("إضافة مصدر"));
	add->setPopupMode(QToolButton::InstantPopup);
	auto *addMenu = new QMenu(add);
	add->setMenu(addMenu);
	connect(addMenu, &QMenu::aboutToShow, this, [this, addMenu]() { fillAddMenu(addMenu); });
	auto *remove = Theme::iconButton("minus", QStringLiteral("حذف المصدر"));
	auto *props = Theme::iconButton("gear", QStringLiteral("الخصائص"));
	auto *filters = Theme::iconButton("filter", QStringLiteral("الفلاتر"));
	auto *up = Theme::iconButton("up", QStringLiteral("لفوق"));
	auto *down = Theme::iconButton("down", QStringLiteral("لتحت"));
	// hide / lock the selected source, in plain sight (also: the tick box, right-click)
	m_eye = new QToolButton();
	m_eye->setObjectName("icon");
	m_eye->setText(QStringLiteral("👁"));
	m_eye->setToolTip(QStringLiteral("إخفاء / إظهار"));
	m_lock = new QToolButton();
	m_lock->setObjectName("icon");
	m_lock->setText(QStringLiteral("🔓"));
	m_lock->setToolTip(QStringLiteral("قفل المكان"));
	for (auto *b : {m_eye, m_lock}) {
		b->setCursor(Qt::PointingHandCursor);
		b->setStyleSheet(QStringLiteral("font-size:15px"));
	}
	for (QToolButton *b : {add, remove, props, filters, m_eye, m_lock})
		row->addWidget(b);
	row->addStretch();
	row->addWidget(up);
	row->addWidget(down);
	layout->addLayout(row);

	connect(remove, &QToolButton::clicked, this, &SourcesPanel::removeSelected);
	connect(m_eye, &QToolButton::clicked, this, [this]() { toggleHidden(selectedSource()); });
	connect(m_lock, &QToolButton::clicked, this, [this]() { toggleLocked(selectedSource()); });
	connect(props, &QToolButton::clicked, this, [this]() { openProperties(selectedSource()); });
	connect(filters, &QToolButton::clicked, this, [this]() { openFilters(selectedSource()); });
	connect(up, &QToolButton::clicked, this, [this]() { move(OBS_ORDER_MOVE_UP); });
	connect(down, &QToolButton::clicked, this, [this]() { move(OBS_ORDER_MOVE_DOWN); });

	connect(m_list, &QListWidget::currentItemChanged, this, [this](QListWidgetItem *cur) {
		updateButtons();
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
	updateButtons();
}

void SourcesPanel::updateButtons()
{
	obs_source_t *src = selectedSource();
	bool visible = false, locked = false;
	forEachItem(src, [&](obs_sceneitem_t *it, Canvas) {
		visible = visible || obs_sceneitem_visible(it);
		locked = locked || obs_sceneitem_locked(it);
	});
	m_eye->setEnabled(src);
	m_lock->setEnabled(src);
	m_eye->setText(!src || visible ? QStringLiteral("👁") : QStringLiteral("🙈"));
	m_eye->setToolTip(!src || visible ? QStringLiteral("إخفاء") : QStringLiteral("إظهار"));
	m_lock->setText(locked ? QStringLiteral("🔒") : QStringLiteral("🔓"));
	m_lock->setToolTip(locked ? QStringLiteral("فك القفل") : QStringLiteral("قفل المكان"));
}

void SourcesPanel::toggleHidden(obs_source_t *src)
{
	if (!src)
		return;
	bool visible = false;
	forEachItem(src, [&](obs_sceneitem_t *it, Canvas) { visible = visible || obs_sceneitem_visible(it); });
	forEachItem(src, [visible](obs_sceneitem_t *it, Canvas) { obs_sceneitem_set_visible(it, !visible); });
	reload();
}

void SourcesPanel::toggleLocked(obs_source_t *src)
{
	if (!src)
		return;
	bool locked = false;
	forEachItem(src, [&](obs_sceneitem_t *it, Canvas) { locked = locked || obs_sceneitem_locked(it); });
	forEachItem(src, [locked](obs_sceneitem_t *it, Canvas) { obs_sceneitem_set_locked(it, !locked); });
	reload();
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
	obs_sceneitem_t *item = nullptr;
	forEachItem(src, [&item](obs_sceneitem_t *it, Canvas) {
		if (!item)
			item = it;
	});
	if (item)
		ObsCore::get().removeSceneItem(item);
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

// Put the scene's items in the order the list now shows (top row = front), on both canvases.
void SourcesPanel::applyListOrder()
{
	std::vector<obs_source_t *> wanted; // front first
	for (int i = 0; i < m_list->count(); i++)
		wanted.push_back(m_list->item(i)->data(Qt::UserRole).value<obs_source_t *>());
	for (Canvas c : {Canvas::Wide, Canvas::Tall}) {
		const std::vector<obs_sceneitem_t *> items = ObsCore::get().items(c); // front first
		std::vector<obs_sceneitem_t *> order;
		for (obs_source_t *src : wanted)
			for (obs_sceneitem_t *it : items)
				if (obs_sceneitem_get_source(it) == src) {
					order.push_back(it);
					break;
				}
		for (obs_sceneitem_t *it : items) // anything not in the list keeps its place behind
			if (std::find(order.begin(), order.end(), it) == order.end())
				order.push_back(it);
		// position 0 is the back: place from the back forwards
		const int n = int(order.size());
		for (int i = n - 1; i >= 0; i--)
			obs_sceneitem_set_order_position(order[i], n - 1 - i);
	}
}

void SourcesPanel::move(obs_order_movement dir)
{
	obs_source_t *src = selectedSource();
	forEachItem(src, [dir](obs_sceneitem_t *it, Canvas) { obs_sceneitem_set_order(it, dir); });
}

void SourcesPanel::showItemMenu(obs_source_t *src, const QPoint &globalPos)
{
	QMenu menu(this);
	QMenu *addMenu = menu.addMenu(Theme::icon("plus"), QStringLiteral("إضافة مصدر"));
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

		bool shown = false;
		forEachItem(src, [&shown](obs_sceneitem_t *it, Canvas) { shown = shown || obs_sceneitem_visible(it); });
		menu.addAction(shown ? QStringLiteral("إخفاء") : QStringLiteral("إظهار"), this, [this, src]() { toggleHidden(src); });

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
