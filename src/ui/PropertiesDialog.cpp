#include "PropertiesDialog.h"

#include "PreviewWidget.h"
#include "PropertiesView.h"

#include <QDialogButtonBox>
#include <QPushButton>
#include <QSplitter>
#include <QVBoxLayout>

PropertiesDialog::PropertiesDialog(obs_source_t *source, QWidget *parent) : QDialog(parent), m_source(source)
{
	setWindowTitle(QStringLiteral("خصائص: %1").arg(QT_UTF8(obs_source_get_name(source))));
	resize(720, 680);
	setAttribute(Qt::WA_DeleteOnClose);

	OBSDataAutoRelease cur = obs_source_get_settings(source);
	m_original = obs_data_create();
	obs_data_apply(m_original, cur);

	auto *layout = new QVBoxLayout(this);
	auto *split = new QSplitter(Qt::Vertical);
	if (obs_source_get_output_flags(source) & OBS_SOURCE_VIDEO) {
		auto *preview = new PreviewWidget(source);
		preview->setMinimumHeight(200);
		split->addWidget(preview);
	}
	m_view = PropertiesView::forSource(source);
	split->addWidget(m_view);
	m_view->setMinimumHeight(220);
	split->setStretchFactor(split->count() - 1, 1);
	split->setChildrenCollapsible(false);
	if (split->count() == 2)
		split->setSizes({270, 410}); // preview must not crowd out the settings
	layout->addWidget(split, 1);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults);
	buttons->button(QDialogButtonBox::Ok)->setText(QStringLiteral("تمام"));
	buttons->button(QDialogButtonBox::Ok)->setObjectName("primary");
	buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("إلغاء"));
	buttons->button(QDialogButtonBox::RestoreDefaults)->setText(QStringLiteral("الافتراضي"));
	layout->addWidget(buttons);

	connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
		m_accepted = true;
		if (m_view->deferred())
			m_view->apply();
		accept();
	});
	connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
	connect(buttons->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, this, [this, split]() {
		OBSDataAutoRelease s = obs_source_get_settings(m_source);
		obs_data_clear(s);
		obs_source_update(m_source, s);
		auto *fresh = PropertiesView::forSource(m_source);
		delete m_view;
		const QList<int> sizes = split->sizes();
		m_view = fresh;
		m_view->setMinimumHeight(220);
		split->addWidget(m_view);
		split->setSizes(sizes);
	});
}

PropertiesDialog::~PropertiesDialog()
{
	if (!m_accepted && m_source) {
		OBSDataAutoRelease s = obs_source_get_settings(m_source);
		obs_data_clear(s);
		obs_data_apply(s, m_original);
		obs_source_update(m_source, s);
	}
}
