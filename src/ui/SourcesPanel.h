#pragma once

#include "obs/ObsCore.h"

#include <QFrame>

class QListWidget;
class QMenu;

// Sources of the current scene (both canvases), OBS-style.
class SourcesPanel : public QFrame {
	Q_OBJECT

public:
	explicit SourcesPanel(QWidget *parent = nullptr);

	void setSelectedSource(obs_source_t *src);
	obs_source_t *selectedSource() const;
	// Context menu for an item (also used by the preview).
	void showItemMenu(obs_source_t *src, const QPoint &globalPos);
	void fillAddMenu(QMenu *menu);

signals:
	void sourceSelected(obs_source_t *src);

private:
	void reload();
	void removeSelected();
	void openProperties(obs_source_t *src);
	void openFilters(obs_source_t *src);
	void move(obs_order_movement dir);
	void forEachItem(obs_source_t *src, const std::function<void(obs_sceneitem_t *, Canvas)> &fn);

	QListWidget *m_list;
	bool m_reloading = false;
};
