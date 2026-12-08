#pragma once

#include "Theme.h"

#include <QPainter>
#include <QSplitter>
#include <QSplitterHandle>

// A splitter whose drag handle shows a small rounded grip in the middle,
// gold while the mouse is on it, so it is clear the sections can be resized.
class GripSplitter : public QSplitter {
public:
	explicit GripSplitter(Qt::Orientation o, QWidget *parent = nullptr) : QSplitter(o, parent) {}

protected:
	class Handle : public QSplitterHandle {
	public:
		Handle(Qt::Orientation o, QSplitter *parent) : QSplitterHandle(o, parent)
		{
			setAttribute(Qt::WA_Hover);
			setToolTip(QStringLiteral("اسحب لتكبّر أو تصغّر"));
		}

	protected:
		void paintEvent(QPaintEvent *) override
		{
			const Theme::Palette &t = Theme::current();
			const bool hot = underMouse() || m_pressed;
			QColor c = hot ? t.accent : t.lineHover;
			if (!hot)
				c.setAlpha(170);
			QPainter p(this);
			p.setRenderHint(QPainter::Antialiasing);
			p.setPen(Qt::NoPen);
			p.setBrush(c);
			const qreal len = hot ? 54 : 36, thick = hot ? 4 : 3;
			const QRectF r = orientation() == Qt::Horizontal
						 ? QRectF((width() - thick) / 2.0, (height() - len) / 2.0, thick, len)
						 : QRectF((width() - len) / 2.0, (height() - thick) / 2.0, len, thick);
			p.drawRoundedRect(r, thick / 2, thick / 2);
		}
		bool event(QEvent *e) override
		{
			switch (e->type()) {
			case QEvent::HoverEnter:
			case QEvent::HoverLeave:
				update();
				break;
			case QEvent::MouseButtonPress:
				m_pressed = true;
				update();
				break;
			case QEvent::MouseButtonRelease:
				m_pressed = false;
				update();
				break;
			default:
				break;
			}
			return QSplitterHandle::event(e);
		}

	private:
		bool m_pressed = false;
	};

	QSplitterHandle *createHandle() override { return new Handle(orientation(), this); }
};
