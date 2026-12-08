#pragma once

#include <QFrame>

class QComboBox;
class QSpinBox;

// Scene transition type + duration.
class TransitionsPanel : public QFrame {
	Q_OBJECT
public:
	explicit TransitionsPanel(QWidget *parent = nullptr);

private:
	QComboBox *m_type;
	QSpinBox *m_duration;
};
