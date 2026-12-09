#pragma once

#include "ObsCore.h"
#include "platforms/Platform.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QTimer>

// Runs every output: one RTMP stream per enabled destination (all at the same
// time, sharing one encoder per canvas), recording, replay buffer and the
// virtual camera.
class OutputManager : public QObject {
	Q_OBJECT

public:
	// Video bitrate the canvas encoder will use: the user's setting, lowered
	// to the strictest limit among the enabled platforms on that canvas.
	// limitedBy receives that platform's name when it lowered the value.
	static int effectiveBitrate(Canvas c, QString *limitedBy = nullptr);
	static int requestedBitrate(Canvas c);

	enum class DestState { Idle, Preparing, Connecting, Live, Reconnecting, Failed };

	struct DestStatus {
		QString id;
		QString name;
		Canvas canvas = Canvas::Wide;
		DestState state = DestState::Idle;
		QString message;
		double kbps = 0;
		int droppedFrames = 0;
		int totalFrames = 0;
	};

	static OutputManager &get();

	bool streaming() const { return m_streamStarting || !m_streams.isEmpty(); }
	bool recording() const;
	bool replayActive() const;
	bool virtualCamActive() const;
	bool anyActive() const;

	// Asks every linked + enabled platform for an ingest, then starts all streams.
	void startStreaming();
	void stopStreaming();
	bool startRecording(QString &error);
	void stopRecording();
	bool startReplay(QString &error);
	void stopReplay();
	bool saveReplay();
	bool startVirtualCam(QString &error);
	void stopVirtualCam();

	QList<DestStatus> destinations() const;
	QString lastRecordingPath() const { return m_lastRecording; }
	qint64 streamSeconds() const;
	qint64 recordSeconds() const;

	// Stops everything (application exit).
	void shutdown();

signals:
	void streamingChanged(bool on);
	void recordingChanged(bool on);
	void replayChanged(bool on);
	void virtualCamChanged(bool on);
	void destinationsChanged();
	void statsUpdated();
	void message(const QString &text, bool error);

private:
	struct Stream {
		QString id;
		Platform *platform = nullptr;
		Canvas canvas = Canvas::Wide;
		OBSOutputAutoRelease output;
		OBSServiceAutoRelease service;
		DestState state = DestState::Preparing;
		QString message;
		uint64_t lastBytes = 0;
		qint64 lastBytesMs = 0;
		double kbps = 0;
		QList<QMetaObject::Connection> prepConns;
	};

	OutputManager();
	obs_encoder_t *videoEncoder(Canvas c);
	obs_encoder_t *audioEncoder();
	obs_encoder_t *createVideoEncoder(Canvas c, bool forRecording = false);
	void releaseUnusedEncoders();
	void onPrepared(const QString &id, const StreamEndpoint &ep);
	void onPrepareFailed(const QString &id, const QString &message);
	void finishPreparing();
	bool startStreamOutput(Stream &s, const StreamEndpoint &ep);
	void connectOutputSignals(obs_output_t *out, const QString &id);
	void outputStopped(const QString &id, int code, const QString &error);
	void tick();
	QString recordingPath(const QString &ext) const;

	static void onOutputStart(void *data, calldata_t *cd);
	static void onOutputStop(void *data, calldata_t *cd);
	static void onOutputReconnect(void *data, calldata_t *cd);
	static void onOutputReconnected(void *data, calldata_t *cd);

	QHash<QString, Stream *> m_streams;
	QHash<QString, QString> m_failed; // destinations that failed this session: id -> message
	bool m_streamStarting = false;
	int m_pending = 0;
	int m_attempt = 0; // counts «go live» presses (late platform answers)
	QTimer m_prepareTimeout;
	QTimer m_stats;

	OBSEncoderAutoRelease m_videoEnc[2];
	OBSEncoderAutoRelease m_recordEnc; // own high-quality encoder, when record/quality = "high"
	OBSEncoderAutoRelease m_audioEnc;
	OBSOutputAutoRelease m_record;
	OBSOutputAutoRelease m_replay;
	OBSOutputAutoRelease m_virtualCam;
	qint64 m_streamStartMs = 0;
	qint64 m_recordStartMs = 0;
	QString m_lastRecording;
};
