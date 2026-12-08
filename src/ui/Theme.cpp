#include "Theme.h"

#include "app/Settings.h"

#include <QApplication>
#include <QDir>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QPixmap>
#include <QToolButton>
#include <cmath>
#include <QProxyStyle>
#include <QStyleFactory>

namespace {
// Fusion everywhere, minus the stock icons it puts on dialog buttons
// (green tick, red cross, floppy disk) which clash with the gold theme.
class StudioStyle : public QProxyStyle {
public:
	StudioStyle() : QProxyStyle(QStyleFactory::create("Fusion")) {}
	int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget,
		      QStyleHintReturn *ret) const override
	{
		if (hint == SH_DialogButtonBox_ButtonsHaveIcons)
			return 0;
		return QProxyStyle::styleHint(hint, option, widget, ret);
	}

	// message box icons drawn in the theme's colours instead of Fusion's
	// blue/yellow clip-art
	QIcon standardIcon(StandardPixmap sp, const QStyleOption *option, const QWidget *widget) const override
	{
		QString glyph;
		QColor color("#f6c24a");
		switch (sp) {
		case SP_MessageBoxQuestion:
			glyph = "?";
			break;
		case SP_MessageBoxInformation:
			glyph = "i";
			break;
		case SP_MessageBoxWarning:
			glyph = "!";
			break;
		case SP_MessageBoxCritical:
			glyph = "!";
			color = QColor("#ff5a5a");
			break;
		default:
			return QProxyStyle::standardIcon(sp, option, widget);
		}
		QIcon icon;
		for (int size : {32, 64}) {
			QPixmap pm(size, size);
			pm.fill(Qt::transparent);
			QPainter p(&pm);
			p.setRenderHint(QPainter::Antialiasing);
			const qreal pen = size / 16.0;
			p.setPen(QPen(color, pen));
			QColor fill = color;
			fill.setAlpha(28);
			p.setBrush(fill);
			p.drawEllipse(QRectF(pen, pen, size - 2 * pen, size - 2 * pen));
			QFont f = p.font();
			f.setBold(true);
			f.setPixelSize(int(size * 0.55));
			p.setFont(f);
			p.drawText(QRect(0, 0, size, size), Qt::AlignCenter, glyph);
			p.end();
			icon.addPixmap(pm);
		}
		return icon;
	}
};
} // namespace

static const char *kStyle = R"(
* { outline: 0; }
QWidget { background: #0d0b07; color: #f3ead3; font-family: "__FONT__"; font-size: 13px; }
QMainWindow::separator, QSplitter::handle { background: #0d0b07; }
QSplitter::handle:horizontal { width: 4px; }
QSplitter::handle:vertical { height: 4px; }
QMenuBar { background: #0d0b07; border-bottom: 1px solid #2a2418; }
QMenuBar::item { padding: 6px 12px; background: transparent; }
QMenuBar::item:selected { background: #2a2418; color: #f6c24a; border-radius: 4px; }
QMenu { background: #16130c; border: 1px solid #2a2418; padding: 4px; }
QMenu::item { padding: 6px 22px; border-radius: 4px; }
QMenu::item:selected { background: #f6c24a; color: #0d0b07; }
QMenu::item:disabled { color: #5f5747; }
QMenu::indicator { width: 14px; height: 14px; }
QMenu::indicator:checked { image: url(:/ui/check-disabled.png); }
QMenu::separator { height: 1px; background: #2a2418; margin: 4px 6px; }

QFrame#panel { background: #16130c; border: 1px solid #2a2418; border-radius: 8px; }
QLabel#panelTitle { background: transparent; color: #f6c24a; font-weight: bold; font-size: 13px; padding: 2px 2px 6px 2px; }
QLabel#hint { color: #9a8f76; background: transparent; }
QLabel { background: transparent; }

QPushButton { background: #221d13; border: 1px solid #3a3122; border-radius: 6px; padding: 7px 14px; color: #f3ead3; }
QPushButton:hover { border-color: #f6c24a; color: #f6c24a; }
QPushButton:pressed { background: #2a2418; }
QPushButton:disabled { color: #5f5747; border-color: #2a2418; }
QPushButton:checked { background: #3a2f16; border-color: #f6c24a; color: #f6c24a; }
QPushButton#primary { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #f8d06a, stop:1 #d9a72c); color: #1a1408; border: 0; font-weight: bold; }
QPushButton#primary:hover { background: #ffd977; color: #1a1408; }
QPushButton#primary:checked, QPushButton#live { background: #ff3b3b; color: white; border: 0; font-weight: bold; }
QPushButton#danger { color: #ff7a7a; }
QToolButton { background: transparent; border: 1px solid transparent; border-radius: 5px; padding: 4px; color: #f3ead3; }
QToolButton:hover { border-color: #3a3122; background: #221d13; color: #f6c24a; }
QToolButton:checked { background: #3a2f16; color: #f6c24a; border-color: #f6c24a; }
QToolButton#icon { padding: 0; border: 1px solid transparent; border-radius: 6px; background: transparent; }
QToolButton#icon:hover { background: #221d13; border-color: #3a3122; }
QToolButton#icon:pressed { background: #2a2418; }
QToolButton#icon:checked { background: #3a1414; border-color: #6b2323; }
QToolButton#icon::menu-indicator { image: none; width: 0; }
QToolButton#seg { padding: 6px 16px; border: 1px solid #3a3122; border-radius: 0; }
QToolButton#seg:checked { background: #f6c24a; color: #1a1408; font-weight: bold; }

QListWidget, QTreeWidget, QTableWidget { background: #0f0d08; border: 1px solid #2a2418; border-radius: 6px; padding: 2px; }
QListWidget::item { padding: 6px 6px; border-radius: 4px; }
QListWidget::item:hover { background: #1d1910; }
QListWidget::item:selected { background: #3a2f16; color: #f6c24a; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit, QKeySequenceEdit {
  background: #0f0d08; border: 1px solid #3a3122; border-radius: 6px; padding: 5px 8px; selection-background-color: #f6c24a; selection-color: #0d0b07; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus { border-color: #f6c24a; }
QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: center right; width: 24px; border: 0; }
QComboBox::down-arrow { image: url(:/ui/chevron-down.png); width: 12px; height: 12px; }
QComboBox::down-arrow:hover, QComboBox::down-arrow:on { image: url(:/ui/chevron-down-hover.png); }
QComboBox::down-arrow:disabled { image: url(:/ui/chevron-down-disabled.png); }
QComboBox:disabled, QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled { color: #5f5747; border-color: #2a2418; }
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { subcontrol-origin: border; width: 20px; border: 0; background: transparent; }
QAbstractSpinBox::up-button { subcontrol-position: top right; margin-top: 3px; }
QAbstractSpinBox::down-button { subcontrol-position: bottom right; margin-bottom: 3px; }
QAbstractSpinBox::up-button:hover, QAbstractSpinBox::down-button:hover { background: #221d13; border-radius: 4px; }
QAbstractSpinBox::up-arrow { image: url(:/ui/chevron-up.png); width: 10px; height: 10px; }
QAbstractSpinBox::down-arrow { image: url(:/ui/chevron-down.png); width: 10px; height: 10px; }
QAbstractSpinBox::up-arrow:hover { image: url(:/ui/chevron-up-hover.png); }
QAbstractSpinBox::down-arrow:hover { image: url(:/ui/chevron-down-hover.png); }
QAbstractSpinBox::up-arrow:disabled, QAbstractSpinBox::up-arrow:off { image: url(:/ui/chevron-up-disabled.png); }
QAbstractSpinBox::down-arrow:disabled, QAbstractSpinBox::down-arrow:off { image: url(:/ui/chevron-down-disabled.png); }
QComboBox QAbstractItemView { background: #16130c; border: 1px solid #2a2418; selection-background-color: #f6c24a; selection-color: #0d0b07; }
QCheckBox { background: transparent; spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #5f5747; border-radius: 4px; background: #0f0d08; }
QCheckBox::indicator:hover { border-color: #f6c24a; }
QCheckBox::indicator:checked { background: #f6c24a; border-color: #f6c24a; image: url(:/ui/check.png); }
QCheckBox:disabled { color: #5f5747; }
QCheckBox::indicator:disabled { background: #0d0b07; border-color: #2a2418; }
QCheckBox::indicator:checked:disabled { background: #2a2418; border-color: #2a2418; image: url(:/ui/check-disabled.png); }
QRadioButton { background: transparent; spacing: 8px; }
QRadioButton::indicator { width: 14px; height: 14px; border: 1px solid #5f5747; border-radius: 8px; background: #0f0d08; }
QRadioButton::indicator:hover { border-color: #f6c24a; }
QRadioButton::indicator:checked { width: 8px; height: 8px; border: 4px solid #f6c24a; background: #0d0b07; }
QRadioButton:disabled { color: #5f5747; }
QGroupBox { border: 1px solid #2a2418; border-radius: 8px; margin-top: 14px; padding: 10px; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; padding: 0 8px; color: #f6c24a; }

QSlider::groove:horizontal { height: 4px; background: #2a2418; border-radius: 2px; }
QSlider::sub-page:horizontal { background: #f6c24a; border-radius: 2px; }
QSlider::handle:horizontal { width: 14px; margin: -6px 0; background: #f6c24a; border-radius: 7px; }
QSlider::groove:vertical { width: 4px; background: #2a2418; border-radius: 2px; }
QSlider::add-page:vertical { background: #f6c24a; border-radius: 2px; }
QSlider::handle:vertical { height: 14px; margin: 0 -7px; background: #f6c24a; border-radius: 7px; }

QScrollBar:vertical { width: 10px; background: transparent; }
QScrollBar:horizontal { height: 10px; background: transparent; }
QScrollBar::handle { background: #3a3122; border-radius: 4px; min-height: 24px; min-width: 24px; }
QScrollBar::handle:hover { background: #f6c24a; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollArea { border: 0; }

QTabWidget::pane { border: 1px solid #2a2418; border-radius: 6px; }
QTabBar::tab { background: #16130c; padding: 7px 14px; border: 1px solid #2a2418; }
QTabBar::tab:selected { color: #f6c24a; border-bottom: 2px solid #f6c24a; }
QStatusBar { background: #0d0b07; border-top: 1px solid #2a2418; color: #9a8f76; }
QStatusBar QLabel { color: #9a8f76; padding: 0 8px; }
QToolTip { background: #16130c; color: #f3ead3; border: 1px solid #f6c24a; padding: 4px; }
QDialog { background: #0d0b07; }
QListWidget#settingsNav { background: #16130c; border: 0; border-radius: 8px; padding: 6px; font-size: 14px; }
QListWidget#settingsNav::item { padding: 10px 12px; }
QFrame#accountRow { background: #16130c; border: 1px solid #2a2418; border-radius: 8px; }
)";

void Theme::apply(QApplication &app)
{
	app.setStyle(new StudioStyle());

	QPalette p;
	p.setColor(QPalette::Window, bg);
	p.setColor(QPalette::WindowText, text);
	p.setColor(QPalette::Base, QColor("#0f0d08"));
	p.setColor(QPalette::AlternateBase, panel);
	p.setColor(QPalette::Text, text);
	p.setColor(QPalette::Button, panel);
	p.setColor(QPalette::ButtonText, text);
	p.setColor(QPalette::Highlight, gold);
	p.setColor(QPalette::HighlightedText, bg);
	p.setColor(QPalette::ToolTipBase, panel);
	p.setColor(QPalette::ToolTipText, text);
	p.setColor(QPalette::PlaceholderText, muted);
	p.setColor(QPalette::Link, gold);
	app.setPalette(p);

	for (const QString &file : QDir(":/fonts").entryList({"*.ttf"}))
		QFontDatabase::addApplicationFont(":/fonts/" + file);

	applyFont(Settings::get().text("app/font", defaultFont()));
}

static void drawIcon(QPainter &p, const QString &name, const QColor &c)
{
	// 24x24 design grid
	QPen pen(c, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
	p.setPen(pen);
	p.setBrush(Qt::NoBrush);
	if (name == "plus") {
		p.drawLine(QPointF(12, 5), QPointF(12, 19));
		p.drawLine(QPointF(5, 12), QPointF(19, 12));
	} else if (name == "minus") {
		p.drawLine(QPointF(5, 12), QPointF(19, 12));
	} else if (name == "up" || name == "down") {
		QPolygonF tri;
		if (name == "up")
			tri << QPointF(6, 15) << QPointF(12, 9) << QPointF(18, 15);
		else
			tri << QPointF(6, 9) << QPointF(12, 15) << QPointF(18, 9);
		p.drawPolyline(tri);
	} else if (name == "edit") {
		p.drawLine(QPointF(6, 18), QPointF(16.5, 7.5));
		p.drawLine(QPointF(14.5, 5.5), QPointF(18.5, 9.5));
		p.drawLine(QPointF(5, 19), QPointF(9, 19));
	} else if (name == "dots") {
		p.setPen(Qt::NoPen);
		p.setBrush(c);
		for (int y : {6, 12, 18})
			p.drawEllipse(QPointF(12, y), 1.8, 1.8);
	} else if (name == "gear") {
		p.drawEllipse(QPointF(12, 12), 3, 3);
		for (int i = 0; i < 8; i++) {
			const double a = i * 3.14159265358979 / 4;
			p.drawLine(QPointF(12 + 5.5 * std::cos(a), 12 + 5.5 * std::sin(a)),
				   QPointF(12 + 8 * std::cos(a), 12 + 8 * std::sin(a)));
		}
		p.drawEllipse(QPointF(12, 12), 5.5, 5.5);
	} else if (name == "filter") {
		p.drawLine(QPointF(5, 7), QPointF(19, 7));
		p.drawLine(QPointF(5, 12), QPointF(19, 12));
		p.drawLine(QPointF(5, 17), QPointF(19, 17));
		p.setBrush(QColor("#16130c"));
		p.drawEllipse(QPointF(9, 7), 2, 2);
		p.drawEllipse(QPointF(15, 12), 2, 2);
		p.drawEllipse(QPointF(10, 17), 2, 2);
	} else if (name == "save") {
		p.drawLine(QPointF(12, 4), QPointF(12, 14));
		p.drawPolyline(QPolygonF() << QPointF(8, 10.5) << QPointF(12, 14.5) << QPointF(16, 10.5));
		p.drawPolyline(QPolygonF() << QPointF(5, 15) << QPointF(5, 19) << QPointF(19, 19) << QPointF(19, 15));
	} else if (name == "trash") {
		p.drawLine(QPointF(5, 7), QPointF(19, 7));
		p.drawLine(QPointF(10, 4.5), QPointF(14, 4.5));
		p.drawRoundedRect(QRectF(7, 7, 10, 12), 1.5, 1.5);
	} else if (name == "speaker" || name == "speaker-off") {
		QPainterPath body;
		body.moveTo(4, 9.5);
		body.lineTo(7.5, 9.5);
		body.lineTo(12, 5.5);
		body.lineTo(12, 18.5);
		body.lineTo(7.5, 14.5);
		body.lineTo(4, 14.5);
		body.closeSubpath();
		p.drawPath(body);
		if (name == "speaker") {
			p.drawArc(QRectF(10, 8.5, 6, 7), -60 * 16, 120 * 16);
			p.drawArc(QRectF(9, 5.5, 10, 13), -60 * 16, 120 * 16);
		} else {
			p.drawLine(QPointF(15, 9.5), QPointF(20, 14.5));
			p.drawLine(QPointF(20, 9.5), QPointF(15, 14.5));
		}
	}
}

QIcon Theme::icon(const QString &name)
{
	QIcon ic;
	const struct {
		QIcon::Mode mode;
		QColor color;
	} modes[] = {{QIcon::Normal, QColor("#cfc4a8")}, {QIcon::Active, gold}, {QIcon::Disabled, QColor("#5f5747")},
		     {QIcon::Selected, gold}};
	for (const auto &m : modes) {
		for (int scale : {1, 2, 3}) {
			QPixmap pm(24 * scale, 24 * scale);
			pm.fill(Qt::transparent);
			QPainter p(&pm);
			p.setRenderHint(QPainter::Antialiasing);
			p.scale(scale, scale);
			QColor c = m.color;
			if (name == "speaker-off" && m.mode != QIcon::Disabled)
				c = QColor("#ff6b6b");
			drawIcon(p, name, c);
			p.end();
			ic.addPixmap(pm, m.mode);
		}
	}
	return ic;
}

QToolButton *Theme::iconButton(const QString &name, const QString &tooltip)
{
	auto *b = new QToolButton();
	b->setObjectName("icon");
	b->setIcon(icon(name));
	b->setIconSize(QSize(16, 16));
	b->setFixedSize(28, 28);
	b->setToolTip(tooltip);
	b->setAutoRaise(true);
	b->setCursor(Qt::PointingHandCursor);
	return b;
}

QList<QPair<QString, QString>> Theme::fonts()
{
	return {
		{"Tajawal", QStringLiteral("تجوّل (Tajawal)")},
		{"Cairo", QStringLiteral("القاهرة (Cairo)")},
		{"IBM Plex Sans Arabic", QStringLiteral("آي بي إم بلكس (IBM Plex)")},
		{"Almarai", QStringLiteral("المراعي (Almarai)")},
		{"Noto Kufi Arabic", QStringLiteral("نوتو كوفي (Noto Kufi)")},
	};
}

QString Theme::defaultFont()
{
	return "Cairo";
}

void Theme::applyFont(QString family)
{
	if (!QFontDatabase::families().contains(family))
		family = defaultFont();
	QFont f(family);
	f.setPointSizeF(10);
	f.setHintingPreference(QFont::PreferNoHinting);
	f.setStyleStrategy(QFont::PreferAntialias);
	QApplication::setFont(f);
	qApp->setStyleSheet(QString(kStyle).replace("__FONT__", family));
}
