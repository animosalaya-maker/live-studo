#pragma once

#include <QDialog>
#include <QHash>

class QCheckBox;
class QSlider;
class QComboBox;
class QKeySequenceEdit;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QSpinBox;
class QStackedWidget;
class QVBoxLayout;
class Platform;

// Every setting, grouped in pages like OBS: General, Accounts, Stream,
// Output, Recording, Audio, Video, Hotkeys, Advanced.
class SettingsDialog : public QDialog {
	Q_OBJECT

public:
	enum Page { General, Accounts, Stream, Output, Recording, Audio, Video, Hotkeys, Advanced };

	explicit SettingsDialog(QWidget *parent = nullptr);
	~SettingsDialog() override;
	void showPage(Page p);

signals:
	void hotkeysChanged();
	// «خروج من البرنامج» at the bottom of the window
	void exitRequested();

private:
	QWidget *pageGeneral();
	QWidget *pageAccounts();
	QWidget *pageStream();
	QWidget *pageOutput();
	QWidget *pageRecording();
	QWidget *pageAudio();
	QWidget *pageVideo();
	QWidget *pageHotkeys();
	QWidget *pageAdvanced();
	QWidget *accountRow(Platform *p);
	void addPage(const QString &name, QWidget *page);
	void save();

	QListWidget *m_nav;
	QStackedWidget *m_pages;

	// general
	QComboBox *m_language;
	QCheckBox *m_enhanceMic;
	QComboBox *m_font;
	QString m_originalFont;
	QComboBox *m_theme;
	QString m_originalTheme;
	bool m_saved = false;
	QCheckBox *m_confirmStart, *m_confirmStop, *m_recordWithStream;
	QCheckBox *m_hoverSounds;
	QComboBox *m_hoverStyle;
	QSlider *m_hoverVolume;
	// stream
	QLineEdit *m_title;
	QPlainTextEdit *m_description;
	QComboBox *m_privacy;
	// output
	QComboBox *m_encoder, *m_quality;
	QSpinBox *m_bitrateWide, *m_bitrateTall, *m_audioBitrate, *m_keyint, *m_retries, *m_retryDelay;
	QCheckBox *m_reconnect, *m_lowLatency;
	// recording
	QLineEdit *m_recPath;
	QComboBox *m_recFormat, *m_recCanvas, *m_recQuality;
	QSpinBox *m_replaySeconds;
	// audio
	QComboBox *m_sampleRate, *m_channels;
	// video
	QComboBox *m_wideBase, *m_wideOut, *m_tallBase, *m_tallOut, *m_fps, *m_scale;
	// hotkeys
	QHash<QString, QKeySequenceEdit *> m_hotkeys;
};
