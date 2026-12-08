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
QWidget { background: transparent; color: #fbf7ee; font-family: "__FONT__"; font-size: 14px; }
QMainWindow, QDialog, QMessageBox, QInputDialog, QFileDialog, QColorDialog, QFontDialog { background: #0a0907; }
QMainWindow::separator, QSplitter::handle { background: transparent; }
QSplitter::handle:horizontal { width: 10px; }
QSplitter::handle:vertical { height: 10px; }

/* menus */
QMenuBar { background: #0a0907; padding: 4px 8px; }
QMenuBar::item { padding: 7px 14px; background: transparent; border-radius: 9px; color: #e6dcc6; }
QMenuBar::item:selected { background: #1d1a13; color: #f6c24a; }
QMenu { background: #17140e; border: 1px solid #2b261b; border-radius: 12px; padding: 6px; }
QMenu::item { padding: 8px 26px; border-radius: 8px; background: transparent; }
QMenu::item:selected { background: #f6c24a; color: #14100a; }
QMenu::item:disabled { color: #6b634f; }
QMenu::section { color: #f6c24a; padding: 6px 12px; font-weight: bold; }
QMenu::indicator { width: 14px; height: 14px; }
QMenu::indicator:checked { image: url(:/ui/check-disabled.png); }
QMenu::separator { height: 1px; background: #2b261b; margin: 5px 10px; }

/* cards */
QFrame#panel { background: #14120d; border: 1px solid #242017; border-radius: 18px; }
QLabel#panelTitle { color: #f6c24a; font-weight: bold; font-size: 15px; padding: 2px 4px 8px 4px; }
QWidget#previewCard { background: #14120d; border: 1px solid #242017; border-radius: 18px; }
QLabel#hint, QLabel#emptyHint { color: #b3a88f; }
QLabel#emptyHint { padding: 14px; }
QLabel#brand { font-size: 17px; }

/* buttons */
QPushButton { background: #1f1b13; border: 1px solid #312a1d; border-radius: 12px; padding: 9px 16px; color: #fbf7ee; font-weight: 500; }
QPushButton:hover { background: #262117; border-color: #f6c24a; color: #f6c24a; }
QPushButton:pressed { background: #2d271b; }
QPushButton:disabled { color: #6b634f; border-color: #242017; background: #17140e; }
QPushButton:checked { background: #3b3017; border-color: #f6c24a; color: #f6c24a; }
QPushButton#primary { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #ffd56e, stop:1 #e6ad2e); color: #1a1306; border: 0; font-weight: bold; }
QPushButton#primary:hover { background: #ffdc85; color: #1a1306; }
QPushButton#primary:disabled { background: #2a2418; color: #6b634f; }
QPushButton#primary:checked, QPushButton#live { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #ff5555, stop:1 #e02f2f); color: white; border: 0; font-weight: bold; }
QPushButton#danger { color: #ff8585; }
QPushButton#danger:hover { border-color: #ff6b6b; color: #ff6b6b; }

QToolButton { background: transparent; border: 1px solid transparent; border-radius: 9px; padding: 5px; color: #fbf7ee; }
QToolButton:hover { border-color: #312a1d; background: #1f1b13; color: #f6c24a; }
QToolButton:checked { background: #3b3017; color: #f6c24a; border-color: #f6c24a; }
QToolButton#icon { padding: 0; border: 1px solid transparent; border-radius: 9px; background: transparent; }
QToolButton#icon:hover { background: #221e15; border-color: #342d1f; }
QToolButton#icon:pressed { background: #2d271b; }
QToolButton#icon:checked { background: #3a1616; border-color: #6b2525; }
QToolButton#icon::menu-indicator { image: none; width: 0; }
QWidget#segBar { background: #17140e; border: 1px solid #262117; border-radius: 14px; }
QToolButton#seg { padding: 7px 18px; border: 0; border-radius: 11px; color: #d9cfb8; }
QToolButton#seg:hover { background: #221e15; color: #f6c24a; }
QToolButton#seg:checked { background: #f6c24a; color: #1a1306; font-weight: bold; }

/* lists */
QListWidget, QTreeWidget, QTableWidget, QListView { background: #0f0d09; border: 1px solid #211d15; border-radius: 14px; padding: 6px; }
QListWidget::item { padding: 8px 10px; border-radius: 10px; margin: 1px 0; color: #f1e9d6; }
QListWidget::item:hover { background: #1c1912; }
QListWidget::item:selected { background: #3b3017; color: #ffd56e; }

/* inputs */
QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit, QKeySequenceEdit {
  background: #0f0d09; border: 1px solid #2e281c; border-radius: 11px; padding: 7px 10px; color: #fbf7ee;
  selection-background-color: #f6c24a; selection-color: #14100a; }
QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover, QComboBox:hover, QPlainTextEdit:hover { border-color: #463c28; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus, QTextEdit:focus { border-color: #f6c24a; }
QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: center right; width: 26px; border: 0; }
QComboBox::down-arrow { image: url(:/ui/chevron-down.png); width: 12px; height: 12px; }
QComboBox::down-arrow:hover, QComboBox::down-arrow:on { image: url(:/ui/chevron-down-hover.png); }
QComboBox::down-arrow:disabled { image: url(:/ui/chevron-down-disabled.png); }
QComboBox QAbstractItemView { background: #17140e; border: 1px solid #2b261b; border-radius: 10px; padding: 4px;
  selection-background-color: #f6c24a; selection-color: #14100a; outline: 0; }
QComboBox:disabled, QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled { color: #6b634f; border-color: #211d15; }
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { subcontrol-origin: border; width: 22px; border: 0; background: transparent; }
QAbstractSpinBox::up-button { subcontrol-position: top right; margin-top: 4px; }
QAbstractSpinBox::down-button { subcontrol-position: bottom right; margin-bottom: 4px; }
QAbstractSpinBox::up-button:hover, QAbstractSpinBox::down-button:hover { background: #221e15; border-radius: 6px; }
QAbstractSpinBox::up-arrow { image: url(:/ui/chevron-up.png); width: 10px; height: 10px; }
QAbstractSpinBox::down-arrow { image: url(:/ui/chevron-down.png); width: 10px; height: 10px; }
QAbstractSpinBox::up-arrow:hover { image: url(:/ui/chevron-up-hover.png); }
QAbstractSpinBox::down-arrow:hover { image: url(:/ui/chevron-down-hover.png); }
QAbstractSpinBox::up-arrow:disabled, QAbstractSpinBox::up-arrow:off { image: url(:/ui/chevron-up-disabled.png); }
QAbstractSpinBox::down-arrow:disabled, QAbstractSpinBox::down-arrow:off { image: url(:/ui/chevron-down-disabled.png); }

QCheckBox { spacing: 10px; }
QCheckBox::indicator { width: 18px; height: 18px; border: 1px solid #5f5747; border-radius: 6px; background: #0f0d09; }
QCheckBox::indicator:hover { border-color: #f6c24a; }
QCheckBox::indicator:checked { background: #f6c24a; border-color: #f6c24a; image: url(:/ui/check.png); }
QCheckBox:disabled { color: #6b634f; }
QCheckBox::indicator:disabled { background: #0a0907; border-color: #242017; }
QCheckBox::indicator:checked:disabled { background: #2a2418; border-color: #2a2418; image: url(:/ui/check-disabled.png); }
QRadioButton { spacing: 10px; }
QRadioButton::indicator { width: 16px; height: 16px; border: 1px solid #5f5747; border-radius: 9px; background: #0f0d09; }
QRadioButton::indicator:hover { border-color: #f6c24a; }
QRadioButton::indicator:checked { width: 8px; height: 8px; border: 5px solid #f6c24a; background: #0a0907; }
QRadioButton:disabled { color: #6b634f; }
QGroupBox { background: transparent; border: 0; border-top: 1px solid #2a2418; margin-top: 22px; padding: 18px 0 4px 0; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; padding: 0 0 0 10px; color: #f6c24a; font-weight: bold; font-size: 15px; }

QSlider::groove:horizontal { height: 6px; background: #2a2418; border-radius: 3px; }
QSlider::sub-page:horizontal { background: #f6c24a; border-radius: 3px; }
QSlider::handle:horizontal { width: 16px; margin: -6px 0; background: #ffd56e; border: 2px solid #0a0907; border-radius: 9px; }
QSlider::groove:vertical { width: 6px; background: #2a2418; border-radius: 3px; }
QSlider::add-page:vertical { background: #f6c24a; border-radius: 3px; }
QSlider::handle:vertical { height: 16px; margin: 0 -6px; background: #ffd56e; border: 2px solid #0a0907; border-radius: 9px; }

QScrollBar:vertical { width: 10px; background: transparent; margin: 4px 1px; }
QScrollBar:horizontal { height: 10px; background: transparent; margin: 1px 4px; }
QScrollBar::handle { background: #3a3224; border-radius: 4px; min-height: 28px; min-width: 28px; }
QScrollBar::handle:hover { background: #f6c24a; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QScrollArea { border: 0; background: transparent; }

QTabWidget::pane { border: 1px solid #242017; border-radius: 12px; }
QTabBar::tab { background: #17140e; padding: 8px 16px; border: 1px solid #242017; border-radius: 10px; margin: 2px; }
QTabBar::tab:selected { color: #14100a; background: #f6c24a; }
QStatusBar { background: #0a0907; color: #b3a88f; }
QStatusBar::item { border: 0; }
QStatusBar QLabel { color: #c4b99f; padding: 2px 10px; }
QToolTip { background: #17140e; color: #fbf7ee; border: 1px solid #f6c24a; border-radius: 8px; padding: 6px; }

/* settings */
QListWidget#settingsNav { background: #14120d; border: 1px solid #242017; border-radius: 18px; padding: 8px; font-size: 15px; }
QListWidget#settingsNav::item { padding: 12px 16px; border-radius: 12px; margin: 2px 0; color: #e6dcc6; }
QListWidget#settingsNav::item:selected { background: #f6c24a; color: #14100a; font-weight: bold; }
QWidget#settingsPage { background: #14120d; border: 1px solid #242017; border-radius: 18px; }
QFrame#accountRow { background: #1a1711; border: 1px solid #2a2418; border-radius: 16px; }

/* mixer */
MixerStrip { background: #1a1711; border: 1px solid #2a2418; border-radius: 14px; }
QLabel#stripName { font-weight: bold; font-size: 13px; color: #fbf7ee; }
QLabel#stripDb { color: #b3a88f; font-size: 12px; }
)";

void Theme::apply(QApplication &app)
{
	app.setStyle(new StudioStyle());

	QPalette p;
	p.setColor(QPalette::Window, bg);
	p.setColor(QPalette::WindowText, text);
	p.setColor(QPalette::Base, QColor("#0f0d09"));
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
	} modes[] = {{QIcon::Normal, QColor("#e6dcc6")}, {QIcon::Active, gold}, {QIcon::Disabled, QColor("#5f5747")},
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
		{"Rubik", QStringLiteral("روبيك (Rubik)")},
		{"Readex Pro", QStringLiteral("ريدكس (Readex Pro)")},
		{"Alexandria", QStringLiteral("الإسكندرية (Alexandria)")},
		{"Tajawal", QStringLiteral("تجوّل (Tajawal)")},
		{"Cairo", QStringLiteral("القاهرة (Cairo)")},
		{"IBM Plex Sans Arabic", QStringLiteral("آي بي إم بلكس (IBM Plex)")},
		{"Almarai", QStringLiteral("المراعي (Almarai)")},
		{"Noto Kufi Arabic", QStringLiteral("نوتو كوفي (Noto Kufi)")},
	};
}

QString Theme::defaultFont()
{
	return "Rubik";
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
