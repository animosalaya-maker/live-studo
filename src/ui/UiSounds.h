#pragma once

#include <QObject>
#include <QPair>
#include <QString>
#include <QList>

class QApplication;

// A short "tick" when the mouse moves onto anything you can press (buttons,
// menu entries, list rows, tabs...), like a game menu. Same six styles as
// Dismo; the sounds are synthesised in code at start-up (no audio files).
// Settings: app/hover_sounds (on/off), app/hover_sound (style 1-6),
// app/hover_volume (0-100).
namespace UiSounds {

QList<QPair<int, QString>> styles();
int defaultStyle(); // 4 = «قائمة ألعاب»

// Installs the app-wide hover listener.
void install(QApplication &app);
// Re-reads the settings (style / volume / on-off).
void reload();
// Plays a style at a volume once (for the settings preview), even when hover sounds are off.
void preview(int style, int volume);

} // namespace UiSounds
