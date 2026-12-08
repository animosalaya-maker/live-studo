#pragma once

#include <QColor>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>

class QApplication;
class QIcon;
class QToolButton;
class QAbstractButton;

// Looks for live.studio. Each theme is a full palette plus its corner radii;
// the stylesheet, indicator images and drawn icons are all generated from it,
// so switching theme restyles the running app.
namespace Theme {

struct Palette {
	QString id;
	QString name;
	QColor bg, card, cardBorder, raised, input, inputBorder, line, lineHover, hover, pressed;
	QColor text, text2, muted, disabled;
	QColor accent, accentHi, accentLo, accentText, onAccent, sel, selText, title;
	int rCard, rCtrl, rItem, rInput, rList, gap;
};

inline const QColor live("#ff3b3b");
inline const QColor ok("#3ecf6e");
inline const QColor warn("#ff9f43");

QList<Palette> themes();
QString defaultTheme();
const Palette &current();
// Switches the running app to another theme (does not save the choice).
void setTheme(const QString &id);

// Emits changed() after every theme or font switch.
class Notifier : public QObject {
	Q_OBJECT
signals:
	void changed();
};
Notifier *notifier();

void apply(QApplication &app);

// Bundled Arabic fonts (family name, display name). The choice is stored in
// Settings "app/font".
QList<QPair<QString, QString>> fonts();
QString defaultFont();
// Switches the whole interface to another font at once.
void applyFont(QString family);

// Small line icons drawn in code (crisp at any DPI) in the theme's colours:
// plus, minus, gear, up, down, edit, dots, speaker, speaker-off, filter, trash, save.
QIcon icon(const QString &name);
// Sets a themed icon on a button and keeps it in step with theme switches.
void setButtonIcon(QAbstractButton *button, const QString &name);
// Compact square icon button used under lists and in the mixer.
QToolButton *iconButton(const QString &name, const QString &tooltip);
} // namespace Theme
