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
	// Delete (key or button), with a question first.
	void removeSelected();
	void toggleHidden(obs_source_t *src);
	void toggleLocked(obs_source_t *src);

signals:
	void sourceSelected(obs_source_t *src);

private:
	void reload();
	void updateButtons();
	void openProperties(obs_source_t *src);
	void openFilters(obs_source_t *src);
	void move(obs_order_movement dir);
	void applyListOrder();
	void forEachItem(obs_source_t *src, const std::function<void(obs_sceneitem_t *, Canvas)> &fn);

	QListWidget *m_list;
	class QToolButton *m_eye = nullptr;
	class QToolButton *m_lock = nullptr;
	bool m_reloading = false;
};
