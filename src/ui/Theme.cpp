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
#include <QAbstractButton>
#include <QImage>
#include <QStandardPaths>
#include <functional>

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
		QColor color = Theme::current().accent;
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
QWidget { background: transparent; color: {text}; font-family: "{font}"; font-size: 14px; }
QMainWindow, QDialog, QMessageBox, QInputDialog, QFileDialog, QColorDialog, QFontDialog {
  background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {bgTop}, stop:0.35 {bg}, stop:1 {bg}); }
QMainWindow::separator { background: transparent; }
QSplitter::handle { background: transparent; }
QSplitter::handle:horizontal { width: {gap}px; }
QSplitter::handle:vertical { height: {gap}px; }

QMenuBar { background: transparent; padding: 2px 0; }
QMenuBar::item { padding: 7px 14px; background: transparent; border-radius: {rItem}px; color: {text2}; }
QMenuBar::item:selected { background: {hover}; color: {accentText}; }
QMenu { background: {raised}; border: 1px solid {cardEdge}; border-radius: {rCtrl}px; padding: 6px; }
QMenu::item { padding: 8px 26px; border-radius: {rItem}px; background: transparent; color: {text}; }
QMenu::item:selected { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {accentHi}, stop:1 {accent}); color: {onAccent}; }
QMenu::item:disabled { color: {disabled}; }
QMenu::section { color: {accentText}; padding: 6px 12px; font-weight: bold; }
QMenu::indicator { width: 14px; height: 14px; }
QMenu::indicator:checked { image: url("{img}/check-muted.png"); }
QMenu::separator { height: 1px; background: {line}; margin: 5px 10px; }

QFrame#panel { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {cardTop}, stop:1 {card});
  border: 1px solid {cardEdge}; border-bottom: 2px solid {cardShade}; border-radius: {rCard}px; }
QLabel#panelTitle { color: {titleColor}; font-weight: bold; font-size: 15px; padding: 0 4px 6px 4px; }
QWidget#previewCard { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {cardTop}, stop:1 {card});
  border: 1px solid {cardEdge}; border-bottom: 2px solid {cardShade}; border-radius: {rCard}px; }
QLabel#hint, QLabel#emptyHint { color: {muted}; }
QLabel#emptyHint { padding: 14px; }
QLabel#livelyTag { color: {accentText}; font-weight: bold; padding: 0 8px; }
QLabel#brand { font-size: 20px; font-weight: bold; color: {text}; }
QLabel#pageTitle { font-size: 21px; font-weight: bold; color: {text}; }
QFrame#pageLine { background: {line}; border: 0; }

QPushButton { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {raisedTop}, stop:1 {raised});
  border: 1px solid {line}; border-bottom-color: {lineShade}; border-radius: {rCtrl}px; padding: 6px 14px; color: {text}; font-weight: 500; }
QPushButton:hover { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {tintTop}, stop:1 {tint}); border-color: {accent}; color: {accentText}; }
QPushButton:pressed { background: {pressed}; border-color: {accentLo}; padding-top: 7px; padding-bottom: 5px; }
QPushButton:disabled { color: {disabled}; border-color: {cardBorder}; background: {card}; }
QPushButton:checked { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {tintTop}, stop:1 {sel}); border-color: {accent}; color: {accentText}; }
QPushButton#primary { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {accentHi}, stop:0.5 {accent}, stop:1 {accentLo});
  color: {onAccent}; border: 1px solid {accentEdge}; border-top-color: {accentShine}; font-weight: bold; font-size: 14px; padding: 8px 16px; }
QPushButton#primary:hover { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {accentShine}, stop:0.5 {accentHi}, stop:1 {accent}); color: {onAccent}; border-color: {accentEdge}; }
QPushButton#primary:pressed { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {accentLo}, stop:1 {accent}); padding-top: 9px; padding-bottom: 7px; }
QPushButton#primary:disabled { background: {pressed}; color: {disabled}; border-color: {line}; }
QPushButton#goLive { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #ff5a5a, stop:0.5 #e33131, stop:1 #b81f1f);
  color: white; border: 1px solid {accent}; border-top-color: {accentHi}; border-radius: {rCtrl}px; font-weight: bold; font-size: 14px; padding: 8px 16px; }
QPushButton#goLive:hover { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #ff7070, stop:0.5 #f03c3c, stop:1 #c92626); border-color: {accentHi}; }
QPushButton#goLive:pressed { background: #b81f1f; padding-top: 9px; padding-bottom: 7px; }
QPushButton#primary:checked, QPushButton#live { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #ff6b6b, stop:0.5 #f23d3d, stop:1 #d42a2a);
  color: white; border: 1px solid #a81e1e; border-top-color: #ff9a9a; font-weight: bold; }
QPushButton#live:hover { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #ff8080, stop:0.5 #ff4d4d, stop:1 #e03535); color: white; }
QPushButton#danger { background: rgba(255,90,90,0.06); border: 1px solid rgba(255,90,90,0.30); color: #ff7b7b; }
QPushButton#danger:hover { background: rgba(255,90,90,0.15); border-color: #ff6b6b; color: #ff8a8a; }

QToolButton { background: transparent; border: 1px solid transparent; border-radius: {rItem}px; padding: 5px; color: {text}; }
QToolButton:hover { border-color: {line}; background: {hover}; color: {accentText}; }
QToolButton:checked { background: {sel}; color: {accentText}; border-color: {accent}; }
QToolButton#icon { padding: 0; border: 1px solid {line}; border-radius: 12px;
  background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {raisedTop}, stop:1 {raised}); }
QToolButton#icon:hover { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {tintTop}, stop:1 {tint}); border-color: {accent}; }
QToolButton#icon:pressed { background: {pressed}; border-color: {accentLo}; }
QToolButton#icon:disabled { background: transparent; border-color: {cardBorder}; }
QToolButton#icon:checked { background: rgba(255,80,80,0.15); border-color: rgba(255,80,80,0.45); }
QToolButton#icon::menu-indicator { image: none; width: 0; }
QWidget#segBar { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {card}, stop:1 {cardTop}); border: 1px solid {cardEdge}; border-radius: {rSeg}px; }
QToolButton#seg { padding: 7px 18px; border: 0; border-radius: {rSegIn}px; color: {text2}; }
QToolButton#seg:hover { background: {hover}; color: {accentText}; }
QToolButton#seg:checked { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {accentHi}, stop:0.5 {accent}, stop:1 {accentLo}); color: {onAccent}; font-weight: bold; border: 1px solid {accentEdge}; border-top-color: {accentShine}; }

QListWidget, QTreeWidget, QTableWidget, QListView { background: {input}; border: 1px solid {inputBorder}; border-radius: {rList}px; padding: 6px; }
QListWidget::item { padding: 8px 10px; border-radius: {rItem}px; margin: 1px 0; color: {text}; }
QListWidget::item:hover { background: {hover}; }
QListWidget::item:selected { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {tintTop}, stop:1 {sel}); color: {selText}; border: 1px solid {selEdge}; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit, QKeySequenceEdit {
  background: {input}; border: 1px solid {line}; border-radius: {rInput}px; padding: 7px 10px; color: {text};
  selection-background-color: {accent}; selection-color: {onAccent}; }
QLineEdit:hover, QSpinBox:hover, QDoubleSpinBox:hover, QComboBox:hover, QPlainTextEdit:hover { border-color: {lineHover}; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus, QTextEdit:focus { border-color: {accent}; }
QComboBox::drop-down { subcontrol-origin: padding; subcontrol-position: center right; width: 26px; border: 0; }
QComboBox::down-arrow { image: url("{img}/chevron-down.png"); width: 12px; height: 12px; }
QComboBox::down-arrow:hover, QComboBox::down-arrow:on { image: url("{img}/chevron-down-hover.png"); }
QComboBox::down-arrow:disabled { image: url("{img}/chevron-down-disabled.png"); }
QComboBox QAbstractItemView { background: {raised}; border: 1px solid {line}; border-radius: {rItem}px; padding: 4px;
  selection-background-color: {accent}; selection-color: {onAccent}; outline: 0; }
QComboBox:disabled, QLineEdit:disabled, QSpinBox:disabled, QDoubleSpinBox:disabled { color: {disabled}; border-color: {cardBorder}; }
QAbstractSpinBox::up-button, QAbstractSpinBox::down-button { subcontrol-origin: border; width: 22px; border: 0; background: transparent; }
QAbstractSpinBox::up-button { subcontrol-position: top right; margin-top: 4px; }
QAbstractSpinBox::down-button { subcontrol-position: bottom right; margin-bottom: 4px; }
QAbstractSpinBox::up-button:hover, QAbstractSpinBox::down-button:hover { background: {hover}; border-radius: 6px; }
QAbstractSpinBox::up-arrow { image: url("{img}/chevron-up.png"); width: 10px; height: 10px; }
QAbstractSpinBox::down-arrow { image: url("{img}/chevron-down.png"); width: 10px; height: 10px; }
QAbstractSpinBox::up-arrow:hover { image: url("{img}/chevron-up-hover.png"); }
QAbstractSpinBox::down-arrow:hover { image: url("{img}/chevron-down-hover.png"); }
QAbstractSpinBox::up-arrow:disabled, QAbstractSpinBox::up-arrow:off { image: url("{img}/chevron-up-disabled.png"); }
QAbstractSpinBox::down-arrow:disabled, QAbstractSpinBox::down-arrow:off { image: url("{img}/chevron-down-disabled.png"); }

QCheckBox { spacing: 10px; }
QCheckBox::indicator { width: 18px; height: 18px; border: 1px solid {lineHover}; border-radius: 6px; background: {input}; }
QCheckBox::indicator:hover { border-color: {accent}; }
QCheckBox::indicator:checked { background: {accent}; border-color: {accent}; image: url("{img}/check.png"); }
QCheckBox:disabled { color: {disabled}; }
QCheckBox::indicator:disabled { background: {card}; border-color: {cardBorder}; }
QCheckBox::indicator:checked:disabled { background: {pressed}; border-color: {pressed}; image: url("{img}/check-muted.png"); }
QRadioButton { spacing: 10px; }
QRadioButton::indicator { width: 16px; height: 16px; border: 1px solid {lineHover}; border-radius: 9px; background: {input}; }
QRadioButton::indicator:hover { border-color: {accent}; }
QRadioButton::indicator:checked { width: 8px; height: 8px; border: 5px solid {accent}; background: {onAccent}; }
QRadioButton:disabled { color: {disabled}; }
QGroupBox { background: transparent; border: 0; border-top: 1px solid {line}; margin-top: 22px; padding: 18px 0 4px 0; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top left; padding: 0 0 0 10px; color: {titleColor}; font-weight: bold; font-size: 15px; }

QSlider::groove:horizontal { height: 6px; background: {pressed}; border-radius: 3px; }
QSlider::sub-page:horizontal { background: qlineargradient(x1:0,y1:0,x2:1,y2:0, stop:0 {accentLo}, stop:1 {accentHi}); border-radius: 3px; }
QSlider::handle:horizontal { width: 16px; margin: -6px 0; background: qradialgradient(cx:0.5,cy:0.35,radius:0.7, fx:0.5,fy:0.3, stop:0 {accentShine}, stop:1 {accent}); border: 2px solid {card}; border-radius: 9px; }
QSlider::groove:vertical { width: 6px; background: {pressed}; border-radius: 3px; }
QSlider::add-page:vertical { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {accentHi}, stop:1 {accentLo}); border-radius: 3px; }
QSlider::handle:vertical { height: 16px; margin: 0 -6px; background: qradialgradient(cx:0.5,cy:0.35,radius:0.7, fx:0.5,fy:0.3, stop:0 {accentShine}, stop:1 {accent}); border: 2px solid {card}; border-radius: 9px; }

QScrollBar:vertical { width: 10px; background: transparent; margin: 4px 1px; }
QScrollBar:horizontal { height: 10px; background: transparent; margin: 1px 4px; }
QScrollBar::handle { background: {lineHover}; border-radius: 4px; min-height: 28px; min-width: 28px; }
QScrollBar::handle:hover { background: {accent}; }
QScrollBar::add-line, QScrollBar::sub-line { width: 0; height: 0; }
QScrollBar::add-page, QScrollBar::sub-page { background: transparent; }
QScrollArea { border: 0; background: transparent; }

QTabWidget::pane { border: 1px solid {cardBorder}; border-radius: {rCtrl}px; }
QTabBar::tab { background: {card}; padding: 8px 16px; border: 1px solid {cardBorder}; border-radius: {rItem}px; margin: 2px; }
QTabBar::tab:selected { color: {onAccent}; background: {accent}; }
QStatusBar { background: transparent; color: {muted}; }
QStatusBar::item { border: 0; }
QStatusBar QLabel { color: {text2}; padding: 2px 10px; }
QToolTip { background: {raised}; color: {text}; border: 1px solid {accent}; border-radius: 8px; padding: 6px; }

QListWidget#settingsNav { background: {card}; border: 1px solid {cardBorder}; border-radius: {rCard}px; padding: 8px; font-size: 15px; }
QListWidget#settingsNav::item { padding: 12px 16px; border-radius: {rCtrl}px; margin: 2px 0; color: {text2}; }
QListWidget#settingsNav::item:selected { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {accentHi}, stop:0.5 {accent}, stop:1 {accentLo}); color: {onAccent}; font-weight: bold; }
QWidget#settingsPage { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {cardTop}, stop:1 {card}); border: 1px solid {cardEdge}; border-radius: {rCard}px; }
QFrame#accountRow { background: {raised}; border: 1px solid {line}; border-radius: {rCtrl}px; }

MixerStrip { background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 {raisedTop}, stop:1 {raised}); border: 1px solid {line}; border-radius: {rCtrl}px; }
MixerStrip QToolButton#icon { border-radius: 10px; }
QLabel#stripName { font-weight: bold; font-size: 11px; color: {text}; }
QLabel#stripDb { color: {muted}; font-size: 10px; }
)";

QList<Theme::Palette> Theme::themes()
{
	// clang-format off
	return {
		{"studio", QStringLiteral("استوديو (رمادي وفيروزي)"),
		 QColor("#121315"), QColor("#18191c"), QColor("#26282d"), QColor("#222428"), QColor("#0d0e10"), QColor("#2e3036"),
		 QColor("#2e3036"), QColor("#474a52"), QColor("#26292e"), QColor("#2c2f35"),
		 QColor("#e6e8ec"), QColor("#c4c8d0"), QColor("#8a8f99"), QColor("#50545c"),
		 QColor("#2dd4bf"), QColor("#5eead4"), QColor("#14b8a6"), QColor("#2dd4bf"), QColor("#0b1312"), QColor("#1f3532"), QColor("#e6fffb"), QColor("#e6e8ec"),
		 8, 6, 5, 6, 7, 6},
		{"gold", QStringLiteral("ذهبي ملكي"),
		 QColor("#0a0907"), QColor("#14120d"), QColor("#242017"), QColor("#1a1711"), QColor("#0f0d09"), QColor("#211d15"),
		 QColor("#2e281c"), QColor("#463c28"), QColor("#221e15"), QColor("#2d271b"),
		 QColor("#fbf7ee"), QColor("#e6dcc6"), QColor("#b3a88f"), QColor("#6b634f"),
		 QColor("#f6c24a"), QColor("#ffd56e"), QColor("#e6ad2e"), QColor("#f6c24a"), QColor("#1a1306"), QColor("#3b3017"), QColor("#ffd56e"), QColor("#f6c24a"),
		 18, 12, 9, 11, 14, 10},
		{"violet", QStringLiteral("بنفسجي ليلي"),
		 QColor("#0b0a12"), QColor("#14121f"), QColor("#221e35"), QColor("#1b1829"), QColor("#0f0d18"), QColor("#1f1b30"),
		 QColor("#2c2742"), QColor("#433b66"), QColor("#221d38"), QColor("#2a2445"),
		 QColor("#f5f3ff"), QColor("#d9d4f2"), QColor("#a39cc4"), QColor("#5d5778"),
		 QColor("#8b5cf6"), QColor("#a78bfa"), QColor("#7c3aed"), QColor("#b9a2ff"), QColor("#ffffff"), QColor("#2d2258"), QColor("#c9b8ff"), QColor("#b9a2ff"),
		 22, 14, 10, 12, 16, 12},
		{"ocean", QStringLiteral("أزرق احترافي"),
		 QColor("#070b11"), QColor("#0e151e"), QColor("#1a2532"), QColor("#132030"), QColor("#0a1018"), QColor("#182230"),
		 QColor("#22314a"), QColor("#34496a"), QColor("#15253a"), QColor("#1b2d45"),
		 QColor("#eef4fb"), QColor("#c9d6e6"), QColor("#8b9db5"), QColor("#4c5a6e"),
		 QColor("#3b9cff"), QColor("#64b5ff"), QColor("#1f7ae0"), QColor("#6cb8ff"), QColor("#ffffff"), QColor("#123153"), QColor("#9ccfff"), QColor("#6cb8ff"),
		 14, 10, 8, 9, 12, 10},
		{"neon", QStringLiteral("وردي نيون"),
		 QColor("#09090b"), QColor("#121216"), QColor("#202027"), QColor("#18181e"), QColor("#0d0d11"), QColor("#1d1d24"),
		 QColor("#2a2a34"), QColor("#40404d"), QColor("#1f1f27"), QColor("#282832"),
		 QColor("#f7f7fa"), QColor("#d6d6de"), QColor("#9a9aa8"), QColor("#55555f"),
		 QColor("#ff3d7f"), QColor("#ff6b9d"), QColor("#e91e63"), QColor("#ff6b9d"), QColor("#ffffff"), QColor("#3a1427"), QColor("#ff9cbd"), QColor("#ff6b9d"),
		 24, 16, 12, 14, 18, 12},
		{"light", QStringLiteral("فاتح"),
		 QColor("#eceef3"), QColor("#ffffff"), QColor("#dde1e8"), QColor("#f6f7fa"), QColor("#f3f5f8"), QColor("#e2e6ec"),
		 QColor("#d3d8e1"), QColor("#aab3c2"), QColor("#eef0f5"), QColor("#e1e5ec"),
		 QColor("#14181f"), QColor("#2f3643"), QColor("#687182"), QColor("#a7aebb"),
		 QColor("#f2a900"), QColor("#ffbf2e"), QColor("#e09b00"), QColor("#a86f00"), QColor("#1b1300"), QColor("#fff0c7"), QColor("#7a5300"), QColor("#a86f00"),
		 18, 12, 9, 11, 14, 10},
	};
	// clang-format on
}

QString Theme::defaultTheme()
{
	return "gold";
}

static Theme::Palette s_current = Theme::themes().first();
static QString s_font;

const Theme::Palette &Theme::current()
{
	return s_current;
}

Theme::Notifier *Theme::notifier()
{
	static Notifier n;
	return &n;
}

// Chevrons and check marks for the stylesheet, drawn in the theme's colours
// into the cache folder (stylesheets can only take images from files).
static QString writeIndicators(const Theme::Palette &t)
{
	const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + "/theme-" + t.id;
	QDir().mkpath(dir);
	auto save = [&](const QString &name, int size, const std::function<void(QPainter &)> &draw) {
		for (int scale : {1, 2}) {
			QImage img(size * scale, size * scale, QImage::Format_ARGB32_Premultiplied);
			img.fill(Qt::transparent);
			QPainter p(&img);
			p.setRenderHint(QPainter::Antialiasing);
			p.scale(scale * size / 24.0, scale * size / 24.0);
			draw(p);
			p.end();
			img.save(dir + "/" + name + (scale == 2 ? "@2x.png" : ".png"));
		}
	};
	auto chevron = [&](const QString &name, const QColor &c, bool up) {
		save(name, 12, [&](QPainter &p) {
			p.setPen(QPen(c, 2.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			QPolygonF line;
			if (up)
				line << QPointF(6, 15) << QPointF(12, 9) << QPointF(18, 15);
			else
				line << QPointF(6, 9) << QPointF(12, 15) << QPointF(18, 9);
			p.drawPolyline(line);
		});
	};
	auto check = [&](const QString &name, const QColor &c) {
		save(name, 16, [&](QPainter &p) {
			p.setPen(QPen(c, 3.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
			p.drawPolyline(QPolygonF() << QPointF(6, 12.5) << QPointF(10.5, 17) << QPointF(18.5, 7.5));
		});
	};
	chevron("chevron-down", t.text2, false);
	chevron("chevron-up", t.text2, true);
	chevron("chevron-down-hover", t.accentText, false);
	chevron("chevron-up-hover", t.accentText, true);
	chevron("chevron-down-disabled", t.disabled, false);
	chevron("chevron-up-disabled", t.disabled, true);
	check("check", t.onAccent);
	check("check-muted", t.muted);
	return QDir::fromNativeSeparators(dir);
}

static void restyle()
{
	const Theme::Palette &t = s_current;
	QPalette p;
	p.setColor(QPalette::Window, t.bg);
	p.setColor(QPalette::WindowText, t.text);
	p.setColor(QPalette::Base, t.input);
	p.setColor(QPalette::AlternateBase, t.card);
	p.setColor(QPalette::Text, t.text);
	p.setColor(QPalette::Button, t.raised);
	p.setColor(QPalette::ButtonText, t.text);
	p.setColor(QPalette::Highlight, t.accent);
	p.setColor(QPalette::HighlightedText, t.onAccent);
	p.setColor(QPalette::ToolTipBase, t.raised);
	p.setColor(QPalette::ToolTipText, t.text);
	p.setColor(QPalette::PlaceholderText, t.muted);
	p.setColor(QPalette::Link, t.accentText);
	QApplication::setPalette(p);

	// derived shades for depth: lit tops, tinted hovers, gold-touched edges
	auto mix = [](const QColor &a, const QColor &b, double k) {
		return QColor::fromRgbF(a.redF() + (b.redF() - a.redF()) * k, a.greenF() + (b.greenF() - a.greenF()) * k,
					a.blueF() + (b.blueF() - a.blueF()) * k);
	};
	const bool light = t.bg.lightnessF() > 0.5;
	const QColor white(255, 255, 255), black(0, 0, 0);
	const QColor lit = light ? white : mix(white, t.accent, 0.5);
	QString css = QString::fromUtf8(kStyle);
	const QList<QPair<QString, QColor>> colors = {
		{"bgTop", mix(t.bg, t.accent, light ? 0.05 : 0.04)},
		{"cardTop", mix(t.card, lit, light ? 0.6 : 0.045)},
		{"cardEdge", mix(t.cardBorder, t.accent, 0.16)},
		{"cardShade", mix(t.cardBorder, black, light ? 0.12 : 0.35)},
		{"raisedTop", mix(t.raised, lit, light ? 0.7 : 0.06)},
		{"lineShade", mix(t.line, black, light ? 0.12 : 0.35)},
		{"tintTop", mix(t.raised, t.accent, 0.20)},
		{"tint", mix(t.raised, t.accent, 0.10)},
		{"selEdge", mix(t.sel, t.accent, 0.45)},
		{"accentShine", mix(t.accentHi, white, 0.35)},
		{"accentEdge", mix(t.accentLo, black, 0.25)},
		{"bg", t.bg}, {"card", t.card}, {"cardBorder", t.cardBorder}, {"raised", t.raised}, {"input", t.input},
		{"inputBorder", t.inputBorder}, {"lineHover", t.lineHover}, {"line", t.line}, {"hover", t.hover},
		{"pressed", t.pressed}, {"text2", t.text2}, {"text", t.text}, {"muted", t.muted}, {"disabled", t.disabled},
		{"accentHi", t.accentHi}, {"accentLo", t.accentLo}, {"accentText", t.accentText}, {"accent", t.accent},
		{"onAccent", t.onAccent}, {"selText", t.selText}, {"sel", t.sel}, {"titleColor", t.title}};
	for (const auto &c : colors)
		css.replace("{" + c.first + "}", c.second.name());
	const QList<QPair<QString, int>> sizes = {{"rCard", t.rCard}, {"rCtrl", t.rCtrl},   {"rItem", t.rItem},
						  {"rInput", t.rInput}, {"rList", t.rList}, {"gap", t.gap},
						  {"rSeg", t.rCtrl + 2}, {"rSegIn", t.rCtrl - 1}};
	for (const auto &v : sizes)
		css.replace("{" + v.first + "}", QString::number(v.second));
	css.replace("{img}", writeIndicators(t));
	css.replace("{font}", s_font);
	qApp->setStyleSheet(css);

	// icons are pictures, not stylesheet: redraw them in the new colours
	for (QWidget *w : QApplication::allWidgets()) {
		auto *b = qobject_cast<QAbstractButton *>(w);
		const QString name = b ? b->property("themeIcon").toString() : QString();
		if (!name.isEmpty())
			b->setIcon(Theme::icon(name));
	}
	emit Theme::notifier()->changed();
}

void Theme::setTheme(const QString &id)
{
	for (const Palette &t : themes())
		if (t.id == id)
			s_current = t;
	restyle();
}

void Theme::apply(QApplication &app)
{
	app.setStyle(new StudioStyle());
	for (const QString &file : QDir(":/fonts").entryList({"*.ttf"}))
		QFontDatabase::addApplicationFont(":/fonts/" + file);

	// the studio layout in gold with red touches is the look:
	// move everyone onto it once; picking another theme later still sticks
	if (Settings::get().text("app/design", QString()) != "studio-gold") {
		Settings::get().setValue("app/design", "studio-gold");
		Settings::get().setValue("app/theme", defaultTheme());
	}
	const QString id = Settings::get().text("app/theme", defaultTheme());
	for (const Palette &t : themes())
		if (t.id == id)
			s_current = t;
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
		p.setBrush(s_current.card);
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
	} modes[] = {{QIcon::Normal, s_current.text2},
		     {QIcon::Active, s_current.accentText},
		     {QIcon::Disabled, s_current.disabled},
		     {QIcon::Selected, s_current.accentText}};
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

void Theme::setButtonIcon(QAbstractButton *button, const QString &name)
{
	button->setProperty("themeIcon", name);
	button->setIcon(icon(name));
}

QToolButton *Theme::iconButton(const QString &name, const QString &tooltip)
{
	auto *b = new QToolButton();
	b->setObjectName("icon");
	setButtonIcon(b, name);
	b->setIconSize(QSize(13, 13));
	b->setFixedSize(24, 24);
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
	s_font = family;
	restyle();
}
