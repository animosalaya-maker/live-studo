#pragma once

#include "obs/ObsRefs.h"

#include <QFrame>
#include <QWidget>
#include <atomic>

class QVBoxLayout;
class QLabel;
class QSlider;
class QToolButton;

// Horizontal level meter (two thin bars, left→right) fed by an obs_volmeter (peak, dBFS).
class LevelMeter : public QWidget {
	Q_OBJECT
public:
	explicit LevelMeter(QWidget *parent = nullptr);
	void setLevels(float left, float right); // dB, any thread
	void setMuted(bool m) { m_muted = m; }
	QSize sizeHint() const override { return {160, 9}; }

protected:
	void paintEvent(QPaintEvent *) override;

private:
	std::atomic<float> m_level[2];
	float m_shown[2] = {-60.0f, -60.0f};
	float m_hold[2] = {-60.0f, -60.0f};
	int m_holdTicks[2] = {0, 0};
	bool m_muted = false;

	friend class MixerPanel;
	void decay();
};

// One compact mixer row (like OBS): name + dB, meter, fader + mute / FX / menu.
class MixerStrip : public QFrame {
	Q_OBJECT
public:
	MixerStrip(obs_source_t *source, QWidget *parent = nullptr);
	~MixerStrip() override;
	obs_source_t *source() const { return m_source; }
	LevelMeter *meter() const { return m_meter; }

private:
	void updateVolumeLabel();
	void updateMute();
	static void onVolmeter(void *data, const float magnitude[MAX_AUDIO_CHANNELS], const float peak[MAX_AUDIO_CHANNELS],
			       const float inputPeak[MAX_AUDIO_CHANNELS]);
	static void onFader(void *data, float db);
	static void onMute(void *data, calldata_t *cd);
	static void onRename(void *data, calldata_t *cd);
	void showMenu();

	OBSSource m_source;
	obs_fader_t *m_fader = nullptr;
	obs_volmeter_t *m_volmeter = nullptr;
	LevelMeter *m_meter;
	QSlider *m_slider;
	QLabel *m_name;
	QLabel *m_db;
	QToolButton *m_mute;
};

// Bottom panel: all audio sources stacked as compact rows, with "＋"
// to add audio (mic, desktop audio, an app's audio).
class MixerPanel : public QFrame {
	Q_OBJECT
public:
	explicit MixerPanel(QWidget *parent = nullptr);

private:
	void reload();

	QVBoxLayout *m_strips;
	QList<MixerStrip *> m_list;
	QLabel *m_empty;
	class QTimer *m_timer;
};
