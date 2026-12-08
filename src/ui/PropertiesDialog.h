#pragma once

#include "obs/ObsRefs.h"

#include <QDialog>

class PropertiesView;

// "Properties" window of a source: live preview on top, settings below.
// Cancel restores the settings the source had when the window opened.
class PropertiesDialog : public QDialog {
	Q_OBJECT

public:
	PropertiesDialog(obs_source_t *source, QWidget *parent = nullptr);
	~PropertiesDialog() override;

private:
	OBSSource m_source;
	OBSDataAutoRelease m_original;
	PropertiesView *m_view = nullptr;
	bool m_accepted = false;
};
