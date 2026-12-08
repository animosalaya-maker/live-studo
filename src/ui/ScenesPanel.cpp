#include "ScenesPanel.h"

#include "Theme.h"
#include "obs/ObsCore.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QToolButton>
#include <QVBoxLayout>


ScenesPanel::ScenesPanel(QWidget *parent) : QFrame(parent)
{
	setObjectName("panel");
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(12, 12, 12, 12);
	auto *title = new QLabel(QStringLiteral("المشاهد"));
	title->setObjectName("panelTitle");
	layout->addWidget(title);

	m_list = new QListWidget();
	m_list->setContextMenuPolicy(Qt::CustomContextMenu);
	m_list->setEditTriggers(QAbstractItemView::NoEditTriggers);
	layout->addWidget(m_list, 1);

	auto *row = new QHBoxLayout();
	auto *add = Theme::iconButton("plus", QStringLiteral("مشهد جديد"));
	auto *remove = Theme::iconButton("minus", QStringLiteral("حذف المشهد"));
	auto *rename = Theme::iconButton("edit", QStringLiteral("إعادة تسمية"));
	auto *up = Theme::iconButton("up", QStringLiteral("لفوق"));
	auto *down = Theme::iconButton("down", QStringLiteral("لتحت"));
	for (auto *b : {add, remove, rename})
		row->addWidget(b);
	row->addStretch();
	row->addWidget(up);
	row->addWidget(down);
	layout->addLayout(row);

	ObsCore &core = ObsCore::get();
	connect(add, &QToolButton::clicked, this, &ScenesPanel::addScene);
	connect(remove, &QToolButton::clicked, this, &ScenesPanel::removeScene);
	connect(rename, &QToolButton::clicked, this, &ScenesPanel::renameScene);
	connect(up, &QToolButton::clicked, this, [&core, this]() {
		const int r = m_list->currentRow();
		if (r > 0)
			core.moveScene(r, r - 1);
	});
	connect(down, &QToolButton::clicked, this, [&core, this]() {
		const int r = m_list->currentRow();
		if (r >= 0 && r < m_list->count() - 1)
			core.moveScene(r, r + 1);
	});
	connect(m_list, &QListWidget::currentRowChanged, this, [&core](int row) {
		if (row >= 0 && row != core.currentScene())
			core.setCurrentScene(row);
	});
	connect(m_list, &QListWidget::itemDoubleClicked, this, &ScenesPanel::renameScene);
	connect(m_list, &QListWidget::customContextMenuRequested, this, [this](const QPoint &pos) {
		QMenu menu(this);
		menu.addAction(QStringLiteral("مشهد جديد"), this, &ScenesPanel::addScene);
		if (m_list->itemAt(pos)) {
			menu.addAction(QStringLiteral("إعادة تسمية"), this, &ScenesPanel::renameScene);
			menu.addAction(QStringLiteral("حذف"), this, &ScenesPanel::removeScene);
		}
		menu.exec(m_list->viewport()->mapToGlobal(pos));
	});

	connect(&core, &ObsCore::scenesChanged, this, &ScenesPanel::reload);
	connect(&core, &ObsCore::currentSceneChanged, this, [this](int i) {
		const QSignalBlocker b(m_list);
		m_list->setCurrentRow(i);
	});
	reload();
}

void ScenesPanel::reload()
{
	ObsCore &core = ObsCore::get();
	const QSignalBlocker b(m_list);
	m_list->clear();
	for (int i = 0; i < core.sceneCount(); i++)
		m_list->addItem(core.sceneName(i));
	m_list->setCurrentRow(core.currentScene());
}

void ScenesPanel::addScene()
{
	ObsCore &core = ObsCore::get();
	bool ok = false;
	const QString name = QInputDialog::getText(this, QStringLiteral("مشهد جديد"), QStringLiteral("اسم المشهد"), QLineEdit::Normal,
						   core.uniqueSourceName(QStringLiteral("المشهد %1").arg(core.sceneCount() + 1)), &ok);
	if (ok && !name.trimmed().isEmpty())
		core.addScene(name.trimmed());
}

void ScenesPanel::removeScene()
{
	ObsCore &core = ObsCore::get();
	const int r = m_list->currentRow();
	if (r < 0)
		return;
	if (core.sceneCount() <= 1) {
		QMessageBox::information(this, QStringLiteral("حذف"), QStringLiteral("لازم يضل مشهد واحد على الأقل."));
		return;
	}
	if (QMessageBox::question(this, QStringLiteral("حذف المشهد"),
				  QStringLiteral("أكيد بدك تحذف «%1»؟").arg(core.sceneName(r))) == QMessageBox::Yes)
		core.removeScene(r);
}

void ScenesPanel::renameScene()
{
	ObsCore &core = ObsCore::get();
	const int r = m_list->currentRow();
	if (r < 0)
		return;
	bool ok = false;
	const QString name = QInputDialog::getText(this, QStringLiteral("إعادة تسمية"), QStringLiteral("اسم المشهد"),
						   QLineEdit::Normal, core.sceneName(r), &ok);
	if (ok)
		core.renameScene(r, name);
}
