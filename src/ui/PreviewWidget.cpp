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
			drawBox(item, 0.965f, 0.761f, 0.290f, 1.0f, scale, !obs_sceneitem_locked(item)); // locked: a frame, no handles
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
			const float hs = 9.0f / std::max(scale, 0.01f);
			vec3 pts[8];
			for (int i = 0; i < 4; i++) {
				pts[i] = corners[i];
				vec3_set(&pts[4 + i], (corners[i].x + corners[(i + 1) % 4].x) / 2, (corners[i].y + corners[(i + 1) % 4].y) / 2, 0.0f);
			}
			for (const vec3 &c : pts) {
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
		if (!obs_sceneitem_visible(it))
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

// The selected item, if its handles can be used: shown, not locked, not rotated or mirrored.
obs_sceneitem_t *PreviewWidget::transformableSelection() const
{
	obs_source_t *sel = m_selected.load();
	obs_sceneitem_t *item = sel ? itemForSource(sel) : nullptr;
	if (!item || !obs_sceneitem_visible(item) || obs_sceneitem_locked(item))
		return nullptr;
	if (std::fmod(std::abs(obs_sceneitem_get_rot(item)), 360.0f) > 0.01f)
		return nullptr;
	vec2 sc;
	obs_sceneitem_get_scale(item, &sc);
	if (sc.x <= 0.0f || sc.y <= 0.0f)
		return nullptr;
	if (!obs_source_get_width(sel) || !obs_source_get_height(sel))
		return nullptr;
	return item;
}

int PreviewWidget::handleAt(obs_sceneitem_t *item, const QPointF &p, const QPointF &widgetPos) const
{
	matrix4 box;
	obs_sceneitem_get_box_transform(item, &box);
	vec3 a, b;
	vec3_set(&a, 0, 0, 0);
	vec3_set(&b, 1, 1, 0);
	vec3_transform(&a, &a, &box);
	vec3_transform(&b, &b, &box);
	const float x0 = std::min(a.x, b.x), x1 = std::max(a.x, b.x), y0 = std::min(a.y, b.y), y1 = std::max(a.y, b.y);
	// 8 screen pixels around a handle, in canvas units
	const float tol = float(toCanvas(widgetPos + QPointF(8, 0)).x() - p.x());
	const float px = float(p.x()), py = float(p.y()), mx = (x0 + x1) / 2, my = (y0 + y1) / 2;
	auto near = [tol](float v, float t) { return std::abs(v - t) <= tol; };
	int e = 0;
	if (near(px, x0))
		e |= EdgeLeft;
	else if (near(px, x1))
		e |= EdgeRight;
	else if (!near(px, mx))
		e |= 0x100; // not on a handle column
	if (near(py, y0))
		e |= EdgeTop;
	else if (near(py, y1))
		e |= EdgeBottom;
	else if (!near(py, my))
		e |= 0x100;
	if (e & 0x100)
		return 0;
	// the middle point itself is no handle; a column + a row = corner, a column/row + the other middle = edge
	return e;
}

void PreviewWidget::startTransform(obs_sceneitem_t *item, int edges, const QPointF &p, bool crop)
{
	obs_source_t *src = obs_sceneitem_get_source(item);
	obs_sceneitem_get_crop(item, &m_crop0);
	m_src0 = QSizeF(obs_source_get_width(src), obs_source_get_height(src));
	const float cw = std::max(1.0f, float(m_src0.width()) - m_crop0.left - m_crop0.right);
	const float ch = std::max(1.0f, float(m_src0.height()) - m_crop0.top - m_crop0.bottom);
	// where the picture really is (a "fit" box can be bigger than the picture inside it)
	matrix4 draw;
	obs_sceneitem_get_draw_transform(item, &draw);
	vec3 a, b;
	vec3_set(&a, 0, 0, 0);
	vec3_set(&b, cw, ch, 0);
	vec3_transform(&a, &a, &draw);
	vec3_transform(&b, &b, &draw);
	m_rect0 = QRectF(QPointF(std::min(a.x, b.x), std::min(a.y, b.y)), QPointF(std::max(a.x, b.x), std::max(a.y, b.y)));
	vec2_set(&m_scale0, float(m_rect0.width()) / cw, float(m_rect0.height()) / ch);
	// from here on the item is plain: its top-left at pos, its size = scale × picture, like OBS's free transform
	obs_sceneitem_defer_update_begin(item);
	obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_NONE);
	obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_scale(item, &m_scale0);
	vec2 pos;
	vec2_set(&pos, float(m_rect0.left()), float(m_rect0.top()));
	obs_sceneitem_set_pos(item, &pos);
	obs_sceneitem_defer_update_end(item);

	m_dragging = true;
	m_dragItem = item;
	m_dragStart = p;
	m_edges = edges;
	m_cropMode = crop;
}

void PreviewWidget::doTransform(const QPointF &p, Qt::KeyboardModifiers mods)
{
	obs_sceneitem_t *item = m_dragItem;
	const float dx = float(p.x() - m_dragStart.x()), dy = float(p.y() - m_dragStart.y());
	const bool L = m_edges & EdgeLeft, R = m_edges & EdgeRight, T = m_edges & EdgeTop, B = m_edges & EdgeBottom;

	if (m_cropMode) {
		// Alt: cut the picture's sides off (in source pixels), the rest stays where it is
		const float sx = m_scale0.x, sy = m_scale0.y;
		const int W = int(m_src0.width()), H = int(m_src0.height());
		obs_sceneitem_crop c = m_crop0;
		if (L)
			c.left = std::clamp(int(std::lround(m_crop0.left + dx / sx)), 0, W - m_crop0.right - 4);
		if (R)
			c.right = std::clamp(int(std::lround(m_crop0.right - dx / sx)), 0, W - m_crop0.left - 4);
		if (T)
			c.top = std::clamp(int(std::lround(m_crop0.top + dy / sy)), 0, H - m_crop0.bottom - 4);
		if (B)
			c.bottom = std::clamp(int(std::lround(m_crop0.bottom - dy / sy)), 0, H - m_crop0.top - 4);
		vec2 pos;
		vec2_set(&pos, float(m_rect0.left()) + (c.left - m_crop0.left) * sx, float(m_rect0.top()) + (c.top - m_crop0.top) * sy);
		obs_sceneitem_defer_update_begin(item);
		obs_sceneitem_set_crop(item, &c);
		obs_sceneitem_set_pos(item, &pos);
		obs_sceneitem_defer_update_end(item);
		return;
	}

	float x0 = float(m_rect0.left()), x1 = float(m_rect0.right()), y0 = float(m_rect0.top()), y1 = float(m_rect0.bottom());
	if (L)
		x0 += dx;
	if (R)
		x1 += dx;
	if (T)
		y0 += dy;
	if (B)
		y1 += dy;
	// the moving sides stick to the picture's edges (Ctrl: no sticking)
	if (!(mods & Qt::ControlModifier)) {
		const QSizeF base = baseSize();
		const float snap = 10.0f, bw = float(base.width()), bh = float(base.height());
		auto stick = [snap](float &v, float a, float b) {
			if (std::abs(v - a) < snap)
				v = a;
			else if (std::abs(v - b) < snap)
				v = b;
		};
		if (L)
			stick(x0, 0, bw);
		if (R)
			stick(x1, 0, bw);
		if (T)
			stick(y0, 0, bh);
		if (B)
			stick(y1, 0, bh);
	}
	const float minSize = 8.0f;
	if (L)
		x0 = std::min(x0, x1 - minSize);
	if (R)
		x1 = std::max(x1, x0 + minSize);
	if (T)
		y0 = std::min(y0, y1 - minSize);
	if (B)
		y1 = std::max(y1, y0 + minSize);
	// a corner keeps the shape (Shift: free, like OBS); a side stretches one way
	if ((L || R) && (T || B) && !(mods & Qt::ShiftModifier)) {
		const float w0 = float(m_rect0.width()), h0 = float(m_rect0.height());
		float w = x1 - x0, h = y1 - y0;
		if (w / w0 > h / h0)
			h = w * h0 / w0;
		else
			w = h * w0 / h0;
		if (L)
			x0 = x1 - w;
		else
			x1 = x0 + w;
		if (T)
			y0 = y1 - h;
		else
			y1 = y0 + h;
	}
	const float cw = std::max(1.0f, float(m_src0.width()) - m_crop0.left - m_crop0.right);
	const float ch = std::max(1.0f, float(m_src0.height()) - m_crop0.top - m_crop0.bottom);
	vec2 sc, pos;
	vec2_set(&sc, (x1 - x0) / cw, (y1 - y0) / ch);
	vec2_set(&pos, x0, y0);
	obs_sceneitem_defer_update_begin(item);
	obs_sceneitem_set_scale(item, &sc);
	obs_sceneitem_set_pos(item, &pos);
	obs_sceneitem_defer_update_end(item);
}

void PreviewWidget::mousePressEvent(QMouseEvent *e)
{
	if (!m_interactive || e->button() != Qt::LeftButton)
		return QWidget::mousePressEvent(e);
	const QPointF p = toCanvas(e->position());
	// a handle of the selected item: resize it (Alt: crop it)
	if (obs_sceneitem_t *sel = transformableSelection())
		if (const int edges = handleAt(sel, p, e->position())) {
			startTransform(sel, edges, p, e->modifiers() & Qt::AltModifier);
			return;
		}
	obs_sceneitem_t *item = itemAt(p);
	obs_source_t *src = item ? obs_sceneitem_get_source(item) : nullptr;
	m_selected.store(src);
	emit sourceSelected(src);
	if (item && !obs_sceneitem_locked(item)) { // a locked item can be picked, never moved
		m_dragging = true;
		m_dragItem = item;
		m_edges = 0;
		m_dragStart = p;
		obs_sceneitem_get_pos(item, &m_itemStartPos);
	}
}

void PreviewWidget::mouseMoveEvent(QMouseEvent *e)
{
	if (!m_dragging || !m_dragItem) {
		// show which way a handle pulls
		Qt::CursorShape shape = Qt::ArrowCursor;
		if (m_interactive)
			if (obs_sceneitem_t *sel = transformableSelection()) {
				const int h = handleAt(sel, toCanvas(e->position()), e->position());
				const bool horiz = h & (EdgeLeft | EdgeRight), vert = h & (EdgeTop | EdgeBottom);
				if (horiz && vert)
					shape = (h == (EdgeLeft | EdgeTop) || h == (EdgeRight | EdgeBottom)) ? Qt::SizeFDiagCursor : Qt::SizeBDiagCursor;
				else if (horiz)
					shape = Qt::SizeHorCursor;
				else if (vert)
					shape = Qt::SizeVerCursor;
			}
		if (cursor().shape() != shape)
			setCursor(shape);
		return QWidget::mouseMoveEvent(e);
	}
	const QPointF p = toCanvas(e->position());
	if (m_edges) {
		doTransform(p, e->modifiers());
		return;
	}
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
		obs_sceneitem_crop c;
		obs_sceneitem_get_crop(m_dragItem, &c);
		vec2_set(&size, float(int(obs_source_get_width(src)) - c.left - c.right) * scale.x,
			 float(int(obs_source_get_height(src)) - c.top - c.bottom) * scale.y);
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
	m_edges = 0;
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
