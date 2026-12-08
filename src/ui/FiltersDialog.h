#pragma once

#include "obs/ObsRefs.h"

#include <QDialog>

class QListWidget;
class QVBoxLayout;

// Filters of one source. Audio sources get audio filters (noise suppression,
// gate, compressor, gain, EQ, limiter...), video sources get video filters.
class FiltersDialog : public QDialog {
	Q_OBJECT

public:
	FiltersDialog(obs_source_t *source, QWidget *parent = nullptr);

	static QString filterDisplayName(const char *id);

private:
	void reload(int select = -1);
	void showFilter(int row);
	obs_source_t *filterAt(int row) const;
	void addFilter(const char *id);

	OBSSource m_source;
	QListWidget *m_list;
	QVBoxLayout *m_propsBox;
	QWidget *m_props = nullptr;
};
