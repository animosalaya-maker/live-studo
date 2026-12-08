#include "Theme.h"

#include <QApplication>
#include <QFont>
#include <QPalette>
#include <QStyleFactory>

static const char *kStyle = R"(
* { outline: 0; }
QWidget { background: #0d0b07; color: #f3ead3; font-size: 13px; }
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
QToolButton#seg { padding: 6px 16px; border: 1px solid #3a3122; border-radius: 0; }
QToolButton#seg:checked { background: #f6c24a; color: #1a1408; font-weight: bold; }

QListWidget, QTreeWidget, QTableWidget { background: #0f0d08; border: 1px solid #2a2418; border-radius: 6px; padding: 2px; }
QListWidget::item { padding: 6px 6px; border-radius: 4px; }
QListWidget::item:hover { background: #1d1910; }
QListWidget::item:selected { background: #3a2f16; color: #f6c24a; }

QLineEdit, QSpinBox, QDoubleSpinBox, QComboBox, QPlainTextEdit, QTextEdit, QKeySequenceEdit {
  background: #0f0d08; border: 1px solid #3a3122; border-radius: 6px; padding: 5px 8px; selection-background-color: #f6c24a; selection-color: #0d0b07; }
QLineEdit:focus, QSpinBox:focus, QDoubleSpinBox:focus, QComboBox:focus, QPlainTextEdit:focus { border-color: #f6c24a; }
QComboBox::drop-down { border: 0; width: 22px; }
QComboBox QAbstractItemView { background: #16130c; border: 1px solid #2a2418; selection-background-color: #f6c24a; selection-color: #0d0b07; }
QCheckBox { background: transparent; spacing: 8px; }
QCheckBox::indicator { width: 16px; height: 16px; border: 1px solid #5f5747; border-radius: 4px; background: #0f0d08; }
QCheckBox::indicator:checked { background: #f6c24a; border-color: #f6c24a; }
QRadioButton { background: transparent; }
QGroupBox { border: 1px solid #2a2418; border-radius: 8px; margin-top: 14px; padding: 10px; }
QGroupBox::title { subcontrol-origin: margin; subcontrol-position: top right; padding: 0 8px; color: #f6c24a; }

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
	app.setStyle(QStyleFactory::create("Fusion"));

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

	QFont f = app.font();
#ifdef _WIN32
	f.setFamily("Segoe UI");
#endif
	f.setPointSizeF(10);
	app.setFont(f);
	app.setStyleSheet(kStyle);
}
