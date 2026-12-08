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
inline const QColor bg("#0d0b07");
inline const QColor panel("#16130c");
inline const QColor border("#2a2418");
inline const QColor text("#f3ead3");
inline const QColor muted("#9a8f76");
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
