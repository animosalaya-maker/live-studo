#pragma once

#include <QFrame>

class QPushButton;
class QToolButton;

// Right-most panel: start/stop stream, record, replay buffer, virtual camera,
// settings.
class ControlsPanel : public QFrame {
	Q_OBJECT
public:
	explicit ControlsPanel(QWidget *parent = nullptr);

	void toggleStreaming();
	void toggleRecording();

signals:
	void settingsRequested();
	void exitRequested();

private:
	void refresh();

	QPushButton *m_stream;
	QPushButton *m_record;
	QPushButton *m_replay;
	QToolButton *m_saveReplay;
	QPushButton *m_vcam;
};
