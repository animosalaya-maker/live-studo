#include "PreviewWidget.h"

#include "Theme.h"

#include <QGuiApplication>
#include <QMouseEvent>
#include <QPlatformSurfaceEvent>
#include <QWindow>
#include <algorithm>
#include <cmath>
#include <graphics/matrix4.h>
#include <graphics/vec4.h>

#if defined(__linux__)
#include <QtGui/qguiapplication_platform.h>
#endif

PreviewWidget::PreviewWidget(Canvas canvas, QWidget *parent) : QWidget(parent), m_canvas(canvas)
{
	init();
}

PreviewWidget::PreviewWidget(obs_source_t *source, QWidget *parent) : QWidget(parent), m_source(source)
{
	m_interactive = false;
	init();
}

void PreviewWidget::init()
{
	setAttribute(Qt::WA_PaintOnScreen);
	setAttribute(Qt::WA_StaticContents);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_OpaquePaintEvent);
	connect(Theme::notifier(), &Theme::Notifier::changed, this, [this]() {
		if (m_display)
			obs_display_set_background_color(m_display, displayColor());
	});
	setAttribute(Qt::WA_DontCreateNativeAncestors);
	setAttribute(Qt::WA_NativeWindow);
	setMouseTracking(true);
	setMinimumSize(160, 90);
}

PreviewWidget::~PreviewWidget()
{
	destroyDisplay();
}

// the area around the picture takes the theme's card colour (libobs wants 0xAABBGGRR)
uint32_t PreviewWidget::displayColor()
{
	const QColor c = Theme::current().card;
	return 0xFF000000u | (uint32_t(c.blue()) << 16) | (uint32_t(c.green()) << 8) | uint32_t(c.red());
}

void PreviewWidget::createDisplay()
{
	if (m_display || !windowHandle() || !isVisible())
		return;
	const qreal dpr = devicePixelRatioF();
	gs_init_data info{};
	info.cx = uint32_t(std::max(1.0, width() * dpr));
	info.cy = uint32_t(std::max(1.0, height() * dpr));
	info.format = GS_BGRA;
	info.zsformat = GS_ZS_NONE;
#ifdef _WIN32
	info.window.hwnd = reinterpret_cast<void *>(winId());
#else
	if (auto *x11 = qApp->nativeInterface<QNativeInterface::QX11Application>())
		info.window.display = x11->display();
	info.window.id = uint32_t(winId());
#endif
	m_display = obs_display_create(&info, displayColor());
	if (m_display)
		obs_display_add_draw_callback(m_display, draw, this);
}

void PreviewWidget::destroyDisplay()
{
	if (!m_display)
		return;
	obs_display_remove_draw_callback(m_display, draw, this);
	obs_display_destroy(m_display);
	m_display = nullptr;
}

void PreviewWidget::showEvent(QShowEvent *e)
{
	QWidget::showEvent(e);
	createDisplay();
}

void PreviewWidget::resizeEvent(QResizeEvent *e)
{
	QWidget::resizeEvent(e);
	createDisplay();
	if (m_display) {
		const qreal dpr = devicePixelRatioF();
		obs_display_resize(m_display, uint32_t(std::max(1.0, width() * dpr)), uint32_t(std::max(1.0, height() * dpr)));
	}
}

bool PreviewWidget::event(QEvent *e)
{
	if (e->type() == QEvent::PlatformSurface) {
		// the native window is recreated when the widget is re-parented
		auto *pe = static_cast<QPlatformSurfaceEvent *>(e);
		if (pe->surfaceEventType() == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed)
			destroyDisplay();
		else
			QMetaObject::invokeMethod(this, [this]() { createDisplay(); }, Qt::QueuedConnection);
	}
	return QWidget::event(e);
}

QSizeF PreviewWidget::baseSize() const
{
	if (m_source) {
		const uint32_t w = obs_source_get_width(m_source), h = obs_source_get_height(m_source);
		return {double(std::max(w, 1u)), double(std::max(h, 1u))};
	}
	const CanvasSize sz = ObsCore::get().canvasSize(m_canvas);
	return {double(sz.baseW), double(sz.baseH)};
}

void PreviewWidget::viewport(int cx, int cy, int &x, int &y, int &w, int &h, float &scale) const
{
	const QSizeF base = baseSize();
	const int pad = m_source ? 0 : 6;
	const double availW = std::max(1, cx - pad * 2), availH = std::max(1, cy - pad * 2);
	scale = float(std::min(availW / base.width(), availH / base.height()));
	w = int(base.width() * scale);
	h = int(base.height() * scale);
	x = (cx - w) / 2;
	y = (cy - h) / 2;
}

QPointF PreviewWidget::toCanvas(const QPointF &p) const
{
	const qreal dpr = devicePixelRatioF();
	int x, y, w, h;
	float scale;
	viewport(int(width() * dpr), int(height() * dpr), x, y, w, h, scale);
	return {(p.x() * dpr - x) / scale, (p.y() * dpr - y) / scale};
}

obs_scene_t *PreviewWidget::currentScene() const
{
	ObsCore &core = ObsCore::get();
	return core.scene(core.currentScene(), m_canvas);
}

void PreviewWidget::draw(void *data, uint32_t cx, uint32_t cy)
{
	auto *self = static_cast<PreviewWidget *>(data);
	int x, y, w, h;
	float scale;
	self->viewport(int(cx), int(cy), x, y, w, h, scale);
	const QSizeF base = self->baseSize();

	gs_viewport_push();
	gs_projection_push();
	gs_ortho(0.0f, float(base.width()), 0.0f, float(base.height()), -100.0f, 100.0f);
	gs_set_viewport(x, y, w, h);

	if (self->m_source) {
		obs_source_video_render(self->m_source);
	} else {
		// canvas background so the 16:9 / 9:16 frame is visible
		gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
		gs_eparam_t *color = gs_effect_get_param_by_name(solid, "color");
		vec4 black;
		vec4_set(&black, 0.0f, 0.0f, 0.0f, 1.0f);
		gs_effect_set_vec4(color, &black);
		while (gs_effect_loop(solid, "Solid"))
			gs_draw_sprite(nullptr, 0, uint32_t(base.width()), uint32_t(base.height()));

		if (self->m_canvas == Canvas::Wide)
			obs_render_main_texture();
		else if (obs_view_t *view = ObsCore::get().tallView())
			obs_view_render(view);
	}

	gs_projection_pop();
	gs_viewport_pop();

	// outlines over the whole preview, not only the picture: an item moved past the edge
	// still shows where it is and can be grabbed back
	if (!self->m_source && self->m_interactive && scale > 0.0f) {
		gs_viewport_push();
		gs_projection_push();
		gs_ortho(-float(x) / scale, float(int(cx) - x) / scale, -float(y) / scale, float(int(cy) - y) / scale, -100.0f, 100.0f);
		gs_set_viewport(0, 0, int(cx), int(cy));
		self->drawSelection(scale);
		gs_projection_pop();
		gs_viewport_pop();
	}
}

void PreviewWidget::drawSelection(float scale)
{
	obs_source_t *sel = m_selected.load();
	const QSizeF base = baseSize();
	for (obs_sceneitem_t *it : ObsCore::itemsOf(currentScene())) {
		if (!obs_sceneitem_visible(it) || obs_sceneitem_get_source(it) == sel)
			continue;
		if (!(obs_source_get_output_flags(obs_sceneitem_get_source(it)) & OBS_SOURCE_VIDEO))
			continue;
		// a faint frame for items that reach past the picture's edge
		matrix4 box;
		obs_sceneitem_get_box_transform(it, &box);
		bool outside = false;
		const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
		for (const auto &q : uv) {
			vec3 c;
			vec3_set(&c, q[0], q[1], 0.0f);
			vec3_transform(&c, &c, &box);
			if (c.x < -1.0f || c.y < -1.0f || c.x > float(base.width()) + 1.0f || c.y > float(base.height()) + 1.0f)
				outside = true;
		}
		if (outside)
			drawBox(it, 0.965f, 0.761f, 0.290f, 0.45f, scale, false);
	}
	if (sel)
		if (obs_sceneitem_t *item = itemForSource(sel); item && obs_sceneitem_visible(item))
			drawBox(item, 0.965f, 0.761f, 0.290f, 1.0f, scale, true);
}

void PreviewWidget::drawBox(obs_sceneitem_t *item, float r, float g, float b, float a, float scale, bool handles)
{
	matrix4 box;
	obs_sceneitem_get_box_transform(item, &box);

	gs_effect_t *solid = obs_get_base_effect(OBS_EFFECT_SOLID);
	gs_eparam_t *color = gs_effect_get_param_by_name(solid, "color");
	vec4 col;
	vec4_set(&col, r, g, b, a);
	gs_effect_set_vec4(color, &col);
	gs_blend_state_push();
	gs_enable_blending(true);
	gs_blend_function(GS_BLEND_SRCALPHA, GS_BLEND_INVSRCALPHA);

	// thickness of 2 screen pixels, in canvas units
	const float t = 2.0f / std::max(scale, 0.01f);
	vec3 corners[4];
	const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
	for (int i = 0; i < 4; i++) {
		vec3_set(&corners[i], uv[i][0], uv[i][1], 0.0f);
		vec3_transform(&corners[i], &corners[i], &box);
	}

	while (gs_effect_loop(solid, "Solid")) {
		for (int i = 0; i < 4; i++) {
			const vec3 &p = corners[i];
			const vec3 &q = corners[(i + 1) % 4];
			const float minX = std::min(p.x, q.x) - t / 2, minY = std::min(p.y, q.y) - t / 2;
			const float w = std::max(std::abs(q.x - p.x), t), h = std::max(std::abs(q.y - p.y), t);
			gs_matrix_push();
			gs_matrix_translate3f(minX, minY, 0.0f);
			gs_draw_sprite(nullptr, 0, uint32_t(std::max(1.0f, w)), uint32_t(std::max(1.0f, h)));
			gs_matrix_pop();
		}
		if (handles) {
			const float hs = 8.0f / std::max(scale, 0.01f);
			for (const vec3 &c : corners) {
				gs_matrix_push();
				gs_matrix_translate3f(c.x - hs / 2, c.y - hs / 2, 0.0f);
				gs_draw_sprite(nullptr, 0, uint32_t(std::max(1.0f, hs)), uint32_t(std::max(1.0f, hs)));
				gs_matrix_pop();
			}
		}
	}
	gs_blend_state_pop();
}

obs_sceneitem_t *PreviewWidget::itemForSource(obs_source_t *src) const
{
	for (obs_sceneitem_t *it : ObsCore::itemsOf(currentScene()))
		if (obs_sceneitem_get_source(it) == src)
			return it;
	return nullptr;
}

obs_sceneitem_t *PreviewWidget::itemAt(const QPointF &p) const
{
	for (obs_sceneitem_t *it : ObsCore::itemsOf(currentScene())) { // top-most first
		if (!obs_sceneitem_visible(it) || obs_sceneitem_locked(it))
			continue;
		obs_source_t *src = obs_sceneitem_get_source(it);
		if (!(obs_source_get_output_flags(src) & OBS_SOURCE_VIDEO))
			continue;
		matrix4 box, inv;
		obs_sceneitem_get_box_transform(it, &box);
		matrix4_inv(&inv, &box);
		vec3 pt;
		vec3_set(&pt, float(p.x()), float(p.y()), 0.0f);
		vec3_transform(&pt, &pt, &inv);
		if (pt.x >= 0.0f && pt.x <= 1.0f && pt.y >= 0.0f && pt.y <= 1.0f)
			return it;
	}
	return nullptr;
}

void PreviewWidget::setSelectedSource(obs_source_t *src)
{
	m_selected.store(src);
}

void PreviewWidget::mousePressEvent(QMouseEvent *e)
{
	if (!m_interactive || e->button() != Qt::LeftButton)
		return QWidget::mousePressEvent(e);
	const QPointF p = toCanvas(e->position());
	obs_sceneitem_t *item = itemAt(p);
	obs_source_t *src = item ? obs_sceneitem_get_source(item) : nullptr;
	m_selected.store(src);
	emit sourceSelected(src);
	if (item) {
		m_dragging = true;
		m_dragItem = item;
		m_dragStart = p;
		obs_sceneitem_get_pos(item, &m_itemStartPos);
	}
}

void PreviewWidget::mouseMoveEvent(QMouseEvent *e)
{
	if (!m_dragging || !m_dragItem)
		return QWidget::mouseMoveEvent(e);
	const QPointF p = toCanvas(e->position());
	vec2 pos;
	vec2_set(&pos, m_itemStartPos.x + float(p.x() - m_dragStart.x()), m_itemStartPos.y + float(p.y() - m_dragStart.y()));
	// snap to the canvas edges (within 10 px)
	const QSizeF base = baseSize();
	vec2 size;
	obs_sceneitem_get_bounds(m_dragItem, &size);
	if (obs_sceneitem_get_bounds_type(m_dragItem) == OBS_BOUNDS_NONE) {
		vec2 scale;
		obs_sceneitem_get_scale(m_dragItem, &scale);
		obs_source_t *src = obs_sceneitem_get_source(m_dragItem);
		vec2_set(&size, obs_source_get_width(src) * scale.x, obs_source_get_height(src) * scale.y);
	}
	const float snap = 10.0f;
	if (std::abs(pos.x) < snap)
		pos.x = 0;
	if (std::abs(pos.y) < snap)
		pos.y = 0;
	if (std::abs(pos.x + size.x - float(base.width())) < snap)
		pos.x = float(base.width()) - size.x;
	if (std::abs(pos.y + size.y - float(base.height())) < snap)
		pos.y = float(base.height()) - size.y;
	// never let it go all the way off the picture: at least 60 px (or a quarter of it) stays on
	const float keepX = std::min(60.0f, std::abs(size.x) / 4.0f), keepY = std::min(60.0f, std::abs(size.y) / 4.0f);
	pos.x = std::clamp(pos.x, keepX - std::abs(size.x), float(base.width()) - keepX);
	pos.y = std::clamp(pos.y, keepY - std::abs(size.y), float(base.height()) - keepY);
	if (obs_sceneitem_get_alignment(m_dragItem) == (OBS_ALIGN_LEFT | OBS_ALIGN_TOP))
		obs_sceneitem_set_pos(m_dragItem, &pos);
	else {
		vec2 raw;
		vec2_set(&raw, m_itemStartPos.x + float(p.x() - m_dragStart.x()), m_itemStartPos.y + float(p.y() - m_dragStart.y()));
		obs_sceneitem_set_pos(m_dragItem, &raw);
	}
}

void PreviewWidget::mouseReleaseEvent(QMouseEvent *e)
{
	m_dragging = false;
	m_dragItem = nullptr;
	QWidget::mouseReleaseEvent(e);
}

void PreviewWidget::contextMenuEvent(QContextMenuEvent *e)
{
	if (!m_interactive)
		return;
	obs_sceneitem_t *item = itemAt(toCanvas(QPointF(e->pos())));
	if (item) {
		m_selected.store(obs_sceneitem_get_source(item));
		emit sourceSelected(obs_sceneitem_get_source(item));
	}
	emit contextMenuRequested(item, e->globalPos());
}
