#pragma once

#include <QColor>
#include <QList>
#include <QPair>
#include <QString>

class QApplication;
class QIcon;
class QString;
class QToolButton;

// The gold-on-black look of live.studio.
namespace Theme {
inline const QColor gold("#f6c24a");
inline const QColor goldDark("#c9971f");
inline const QColor bg("#0a0907");
inline const QColor panel("#14120d");
inline const QColor border("#242017");
inline const QColor text("#fbf7ee");
inline const QColor muted("#b3a88f");
inline const QColor live("#ff3b3b");

void apply(QApplication &app);

// Bundled Arabic fonts (family name, display name). The choice is stored in
// Settings "app/font".
QList<QPair<QString, QString>> fonts();
QString defaultFont();
// Switches the whole interface to another font at once.
void applyFont(QString family);

// Small line icons drawn in code (crisp at any DPI):
// plus, minus, gear, up, down, edit, dots, speaker, speaker-off, filter, trash.
QIcon icon(const QString &name);
// Compact square icon button used under lists and in the mixer.
QToolButton *iconButton(const QString &name, const QString &tooltip);
} // namespace Theme
