#pragma once

#include <QColor>

class QApplication;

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
} // namespace Theme
