#include "TransitionsPanel.h"

#include "obs/ObsCore.h"

#include <QComboBox>
#include <QFormLayout>
#include <QLabel>
#include <QSpinBox>
#include <QVBoxLayout>

TransitionsPanel::TransitionsPanel(QWidget *parent) : QFrame(parent)
{
	setObjectName("panel");
	auto *layout = new QVBoxLayout(this);
	layout->setContentsMargins(12, 12, 12, 12);
	auto *title = new QLabel(QStringLiteral("الانتقالات"));
	title->setObjectName("panelTitle");
	layout->addWidget(title);

	// Transitions that work without extra setup.
	const QList<QPair<QString, QString>> known = {
		{"fade_transition", QStringLiteral("تلاشي")},
		{"cut_transition", QStringLiteral("قطع مباشر")},
		{"swipe_transition", QStringLiteral("سحب")},
		{"slide_transition", QStringLiteral("انزلاق")},
		{"fade_to_color_transition", QStringLiteral("تلاشي للون")},
		{"luma_wipe_transition", QStringLiteral("مسح متدرّج")},
	};
	m_type = new QComboBox();
	const char *id = nullptr;
	QStringList available;
	for (size_t i = 0; obs_enum_transition_types(i, &id); i++)
		available << QString::fromUtf8(id);
	for (const auto &k : known)
		if (available.contains(k.first))
			m_type->addItem(k.second, k.first);

	m_duration = new QSpinBox();
	m_duration->setRange(0, 20000);
	m_duration->setSingleStep(50);
	m_duration->setSuffix(QStringLiteral(" ms"));

	auto *form = new QFormLayout();
	form->addRow(QStringLiteral("النوع"), m_type);
	form->addRow(QStringLiteral("المدة"), m_duration);
	layout->addLayout(form);
	layout->addStretch();

	ObsCore &core = ObsCore::get();
	m_type->setCurrentIndex(std::max(0, m_type->findData(core.transitionId())));
	m_duration->setValue(core.transitionDurationMs());
	m_duration->setEnabled(core.transitionId() != "cut_transition");

	auto apply = [this]() {
		const QString id = m_type->currentData().toString();
		m_duration->setEnabled(id != "cut_transition");
		ObsCore::get().setTransition(id, m_duration->value());
	};
	connect(m_type, qOverload<int>(&QComboBox::activated), this, apply);
	connect(m_duration, &QSpinBox::editingFinished, this, apply);
}
