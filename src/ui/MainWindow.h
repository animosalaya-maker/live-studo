#pragma once

#include "obs/ObsCore.h"

#include <QList>
#include <QMainWindow>

class ChatPanel;
class ControlsPanel;
class PreviewWidget;
class QLabel;
class QShortcut;
class QMenuBar;
class QSplitter;
class QToolButton;
class SourcesPanel;

// Studio main window: scenes and sources on the left, the preview in the
// middle, controls and platforms on the right, the audio mixer along the
// bottom; the Lively site buttons sit in the middle of the top row.
class MainWindow : public QMainWindow {
	Q_OBJECT

public:
	MainWindow();
	~MainWindow() override;

	// Commands from the command line / a second instance (--record, --stream).
	void handleCommands(const QStringList &args);

protected:
	void closeEvent(QCloseEvent *e) override;

private:
	void buildMenus();
	QWidget *buildCanvasBar();
	void resetLayout();
	QWidget *buildPlatformsPanel();
	QWidget *buildRightTabs();
	QWidget *buildLivelyBar(QWidget *parent);
	void placeLivelyBar();
	void applyCanvasMode(CanvasMode m);
	void openSettings(int page = 0);
	void selectSource(obs_source_t *src);
	void setupHotkeys();
	void updateStatus();
	void fitTallPreview();
	bool eventFilter(QObject *watched, QEvent *event) override;
	void showMessage(const QString &text, bool error);

	PreviewWidget *m_wide;
	PreviewWidget *m_tall;
	QWidget *m_previewArea;
	QMenuBar *m_menu = nullptr;
	QSplitter *m_vsplit;
	QSplitter *m_panels; // bottom: mixer, transitions
	QSplitter *m_main;   // left column, preview, right column
	QSplitter *m_left;   // scenes, sources
	QSplitter *m_right;  // controls, then platforms | comments
	ChatPanel *m_chat;
	QWidget *m_lively = nullptr;
	QLabel *m_brand = nullptr;
	QWidget *m_livelySpacer = nullptr;
	QLabel *m_livelyTag = nullptr;
	QWidget *m_livelyPacks = nullptr;
	SourcesPanel *m_sources;
	ControlsPanel *m_controls;
	QToolButton *m_modeButtons[3];
	QLabel *m_liveBadge;
	QLabel *m_destLabel;
	QLabel *m_streamTime;
	QLabel *m_recTime;
	QLabel *m_stats;
	QList<QShortcut *> m_shortcuts;
	struct os_cpu_usage_info *m_cpu = nullptr;
	double m_cpuPercent = 0.0;
};
