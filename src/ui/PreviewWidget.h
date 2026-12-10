#pragma once

#include "obs/ObsCore.h"

#include <QWidget>
#include <atomic>

// A native child window libobs draws into (obs_display). Shows either one
// canvas (16:9 or 9:16) with click-to-select / drag-to-move, or one source
// alone (properties and filters dialogs).
class PreviewWidget : public QWidget {
	Q_OBJECT

public:
	explicit PreviewWidget(Canvas canvas, QWidget *parent = nullptr);
	explicit PreviewWidget(obs_source_t *source, QWidget *parent = nullptr);
	~PreviewWidget() override;

	QPaintEngine *paintEngine() const override { return nullptr; }

	void setSelectedSource(obs_source_t *src);
	obs_source_t *selectedSource() const { return m_selected.load(); }
	void setInteractive(bool on) { m_interactive = on; }

signals:
	void sourceSelected(obs_source_t *src);
	void contextMenuRequested(obs_sceneitem_t *item, const QPoint &globalPos);

protected:
	static uint32_t displayColor();
	void showEvent(QShowEvent *e) override;
	void resizeEvent(QResizeEvent *e) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void contextMenuEvent(QContextMenuEvent *e) override;
	bool event(QEvent *e) override;

private:
	void init();
	void createDisplay();
	void destroyDisplay();
	QSizeF baseSize() const;
	// Letterboxed rectangle the canvas occupies, in physical pixels.
	void viewport(int cx, int cy, int &x, int &y, int &w, int &h, float &scale) const;
	QPointF toCanvas(const QPointF &widgetPos) const;
	obs_scene_t *currentScene() const;
	obs_sceneitem_t *itemAt(const QPointF &canvasPos) const;
	obs_sceneitem_t *itemForSource(obs_source_t *src) const;
	static void draw(void *data, uint32_t cx, uint32_t cy);
	void drawSelection(float scale);
	void drawBox(obs_sceneitem_t *item, float r, float g, float b, float a, float scale, bool handles);

	Canvas m_canvas = Canvas::Wide;
	OBSSource m_source; // set = single-source preview
	obs_display_t *m_display = nullptr;
	std::atomic<obs_source_t *> m_selected{nullptr};
	bool m_interactive = true;
	bool m_dragging = false;
	QPointF m_dragStart;
	vec2 m_itemStartPos{};
	OBSSceneItem m_dragItem;
};
