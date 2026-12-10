#include "OutputManager.h"

#include "app/Settings.h"
#include "platforms/PlatformRegistry.h"

#include <QDateTime>
#include <algorithm>
#include <cstring>
#include <QDir>
#include <QFileInfo>

static const char *kStreamPrefix = "ls-stream-";

OutputManager &OutputManager::get()
{
	static OutputManager m;
	return m;
}

OutputManager::OutputManager()
{
	m_prepareTimeout.setSingleShot(true);
	m_prepareTimeout.setInterval(45000);
	connect(&m_prepareTimeout, &QTimer::timeout, this, [this]() {
		const QList<Stream *> streams = m_streams.values(); // onPrepareFailed removes entries
		for (Stream *s : streams)
			if (s->state == DestState::Preparing)
				onPrepareFailed(s->id, QStringLiteral("ما رد الموقع بالوقت المطلوب."));
	});
	m_stats.setInterval(1000);
	connect(&m_stats, &QTimer::timeout, this, &OutputManager::tick);
}

static qint64 nowMs()
{
	return QDateTime::currentMSecsSinceEpoch();
}

// ---------------------------------------------------------------- encoders

static bool encoderAvailable(const char *id)
{
	const char *type = nullptr;
	for (size_t i = 0; obs_enum_encoder_types(i, &type); i++)
		if (strcmp(type, id) == 0)
			return true;
	return false;
}

// Hardware first (NVIDIA, AMD, Intel), software x264 last.
static QStringList encoderCandidates()
{
	const QString choice = Settings::get().text("output/encoder", "auto");
	if (choice == "nvenc")
		return {"obs_nvenc_h264_tex", "jim_nvenc", "obs_x264"};
	if (choice == "amf")
		return {"h264_texture_amf", "obs_x264"};
	if (choice == "qsv")
		return {"obs_qsv11_v2", "obs_qsv11", "obs_x264"};
	if (choice == "x264")
		return {"obs_x264"};
	return {"obs_nvenc_h264_tex", "jim_nvenc", "h264_texture_amf", "obs_qsv11_v2", "obs_x264"};
}

int OutputManager::requestedBitrate(Canvas c)
{
	Settings &s = Settings::get();
	return c == Canvas::Wide ? s.integer("output/bitrate_wide", 8000) : s.integer("output/bitrate_tall", 6000);
}

int OutputManager::effectiveBitrate(Canvas c, QString *limitedBy)
{
	int kbps = requestedBitrate(c);
	for (Platform *p : PlatformRegistry::get().active()) {
		const int cap = p->maxVideoKbps();
		if (p->canvas() == c && cap > 0 && cap < kbps) {
			kbps = cap;
			if (limitedBy)
				*limitedBy = p->name();
		}
	}
	return kbps;
}

// "high" / "balanced" / "light": how much encoder effort goes into each frame.
// Every hardware encoder gets its vendor's quality settings for live streaming.
static void applyQuality(obs_data_t *settings, const QString &id, const QString &q)
{
	const bool high = q == "high", light = q == "light";
	if (id == "obs_x264") {
		// the CPU may be encoding two canvases at once: stay at x264's live-streaming sweet spot
		obs_data_set_string(settings, "preset", light ? "superfast" : "veryfast");
	} else if (id.contains("nvenc")) {
		obs_data_set_string(settings, "preset2", high ? "p6" : light ? "p3" : "p5");
		obs_data_set_string(settings, "tune", "hq");
		obs_data_set_string(settings, "multipass", light ? "disabled" : "qres");
		obs_data_set_bool(settings, "psycho_aq", !light);
		obs_data_set_bool(settings, "lookahead", false); // spikes bitrate under CBR
		obs_data_set_int(settings, "bf", 2);
	} else if (id.contains("amf")) {
		obs_data_set_string(settings, "preset", high ? "quality" : light ? "speed" : "balanced");
		obs_data_set_int(settings, "bf", light ? 0 : 2);
	} else if (id.startsWith("obs_qsv")) {
		obs_data_set_string(settings, "target_usage", high ? "TU2" : light ? "TU7" : "TU4");
	}
}

static bool hardwareEncoderAvailable()
{
	for (const QString &id : encoderCandidates())
		if (id != "obs_x264" && encoderAvailable(id.toUtf8().constData()))
			return true;
	return false;
}

obs_encoder_t *OutputManager::createVideoEncoder(Canvas c, bool forRecording)
{
	video_t *video = c == Canvas::Wide ? obs_get_video() : ObsCore::get().tallVideo();
	if (!video)
		return nullptr;

	Settings &s = Settings::get();
	QString limitedBy;
	// a recording has no platform limits: it gets a much higher, variable bitrate
	const int bitrate = forRecording ? std::max(20000, requestedBitrate(c) * 3) : effectiveBitrate(c, &limitedBy);
	const QString quality = s.text("output/quality", "high");
	const int keyint = s.integer("output/keyint", 2);
	const QString name = forRecording ? "ls-video-record" : c == Canvas::Wide ? "ls-video-wide" : "ls-video-tall";

	for (const QString &id : encoderCandidates()) {
		const QByteArray idUtf8 = id.toUtf8();
		if (!encoderAvailable(idUtf8.constData()))
			continue;
		OBSDataAutoRelease settings = obs_data_create();
		if (forRecording && id == "obs_x264") {
			obs_data_set_string(settings, "rate_control", "CRF");
			obs_data_set_int(settings, "crf", 16);
		} else if (forRecording) {
			obs_data_set_string(settings, "rate_control", "VBR");
			obs_data_set_int(settings, "max_bitrate", bitrate * 3 / 2);
		} else {
			obs_data_set_string(settings, "rate_control", "CBR");
		}
		obs_data_set_int(settings, "bitrate", bitrate);
		obs_data_set_int(settings, "keyint_sec", keyint);
		obs_data_set_string(settings, "profile", "high");
		applyQuality(settings, id, quality);
		obs_encoder_t *enc = obs_video_encoder_create(idUtf8.constData(), name.toUtf8().constData(), settings, nullptr);
		if (!enc)
			continue;
		obs_encoder_set_video(enc, video);
		blog(LOG_INFO, "[live.studio] video encoder for %s canvas: %s @ %d kbps, quality %s%s%s",
		     c == Canvas::Wide ? "wide" : "tall", idUtf8.constData(), bitrate, quality.toUtf8().constData(),
		     limitedBy.isEmpty() ? "" : ", capped for ", limitedBy.toUtf8().constData());
		if (!forRecording && !limitedBy.isEmpty())
			emit message(QStringLiteral("معدل البت للشاشة %1 صار %2 Kbps لأن %3 ما بتقبل أعلى من هيك.")
					     .arg(c == Canvas::Wide ? QStringLiteral("العريضة") : QStringLiteral("الطولية"))
					     .arg(bitrate)
					     .arg(limitedBy),
				     false);
		return enc;
	}
	return nullptr;
}

obs_encoder_t *OutputManager::videoEncoder(Canvas c)
{
	OBSEncoderAutoRelease &slot = m_videoEnc[int(c)];
	if (!slot)
		slot = createVideoEncoder(c);
	return slot;
}

obs_encoder_t *OutputManager::audioEncoder()
{
	if (!m_audioEnc) {
		OBSDataAutoRelease settings = obs_data_create();
		obs_data_set_int(settings, "bitrate", Settings::get().integer("output/audio_bitrate", 160));
		m_audioEnc = obs_audio_encoder_create("ffmpeg_aac", "ls-audio", settings, 0, nullptr);
		if (m_audioEnc)
			obs_encoder_set_audio(m_audioEnc, obs_get_audio());
	}
	return m_audioEnc;
}

void OutputManager::releaseUnusedEncoders()
{
	if (anyActive() || m_streamStarting)
		return;
	m_videoEnc[0] = nullptr;
	m_videoEnc[1] = nullptr;
	m_recordEnc = nullptr;
	m_audioEnc = nullptr;
	ObsCore::get().releaseTallVideo();
}

bool OutputManager::recording() const
{
	return m_record && obs_output_active(m_record);
}

bool OutputManager::replayActive() const
{
	return m_replay && obs_output_active(m_replay);
}

bool OutputManager::virtualCamActive() const
{
	return m_virtualCam && obs_output_active(m_virtualCam);
}

bool OutputManager::anyActive() const
{
	return !m_streams.isEmpty() || recording() || replayActive() || virtualCamActive();
}

// ---------------------------------------------------------------- output signals

static QString idFromOutput(obs_output_t *out)
{
	const QString name = QT_UTF8(obs_output_get_name(out));
	return name.startsWith(kStreamPrefix) ? name.mid(int(strlen(kStreamPrefix))) : name;
}

void OutputManager::onOutputStart(void *data, calldata_t *cd)
{
	auto *self = static_cast<OutputManager *>(data);
	const QString id = idFromOutput(static_cast<obs_output_t *>(calldata_ptr(cd, "output")));
	QMetaObject::invokeMethod(
		self,
		[self, id]() {
			if (Stream *s = self->m_streams.value(id)) {
				s->state = DestState::Live;
				s->message.clear();
				emit self->destinationsChanged();
			} else if (id == "ls-record") {
				emit self->recordingChanged(true);
			} else if (id == "ls-replay") {
				emit self->replayChanged(true);
			} else if (id == "ls-virtualcam") {
				emit self->virtualCamChanged(true);
			}
		},
		Qt::QueuedConnection);
}

void OutputManager::onOutputStop(void *data, calldata_t *cd)
{
	auto *self = static_cast<OutputManager *>(data);
	auto *out = static_cast<obs_output_t *>(calldata_ptr(cd, "output"));
	const QString id = idFromOutput(out);
	const int code = int(calldata_int(cd, "code"));
	const QString err = QT_UTF8(obs_output_get_last_error(out));
	QMetaObject::invokeMethod(self, [self, id, code, err]() { self->outputStopped(id, code, err); }, Qt::QueuedConnection);
}

void OutputManager::onOutputReconnect(void *data, calldata_t *cd)
{
	auto *self = static_cast<OutputManager *>(data);
	const QString id = idFromOutput(static_cast<obs_output_t *>(calldata_ptr(cd, "output")));
	QMetaObject::invokeMethod(
		self,
		[self, id]() {
			if (Stream *s = self->m_streams.value(id)) {
				s->state = DestState::Reconnecting;
				s->message = QStringLiteral("انقطع الاتصال، عم نعيد الاتصال…");
				emit self->destinationsChanged();
			}
		},
		Qt::QueuedConnection);
}

void OutputManager::onOutputReconnected(void *data, calldata_t *cd)
{
	onOutputStart(data, cd);
}

void OutputManager::connectOutputSignals(obs_output_t *out, const QString &)
{
	signal_handler_t *sh = obs_output_get_signal_handler(out);
	signal_handler_connect(sh, "start", onOutputStart, this);
	signal_handler_connect(sh, "stop", onOutputStop, this);
	signal_handler_connect(sh, "reconnect", onOutputReconnect, this);
	signal_handler_connect(sh, "reconnect_success", onOutputReconnected, this);
}

static QString stopMessage(int code, const QString &err)
{
	switch (code) {
	case OBS_OUTPUT_SUCCESS:
		return {};
	case OBS_OUTPUT_BAD_PATH:
		return QStringLiteral("عنوان الخادم غلط.");
	case OBS_OUTPUT_CONNECT_FAILED:
		return QStringLiteral("ما قدرنا نتصل بالخادم. تأكد من الإنترنت.");
	case OBS_OUTPUT_INVALID_STREAM:
		return QStringLiteral("المنصة رفضت مفتاح البث: غلط أو انتهت صلاحيته. حط مفتاح جديد من الإعدادات ← الحسابات.");
	case OBS_OUTPUT_DISCONNECTED:
		return QStringLiteral("انقطع الاتصال بالخادم.");
	case OBS_OUTPUT_NO_SPACE:
		return QStringLiteral("ما في مساحة كافية على القرص.");
	case OBS_OUTPUT_ENCODE_ERROR:
		return QStringLiteral("خطأ بالترميز. جرّب مرمّز تاني من الإعدادات ← المخرجات.");
	default:
		return err.isEmpty() ? QStringLiteral("توقف بخطأ (%1).").arg(code) : err;
	}
}

void OutputManager::outputStopped(const QString &id, int code, const QString &err)
{
	if (Stream *s = m_streams.value(id)) {
		const QString msg = stopMessage(code, err);
		if (code != OBS_OUTPUT_SUCCESS) {
			m_failed.insert(id, msg);
			emit message(QStringLiteral("%1: %2").arg(s->platform->name(), msg), true);
		}
		s->platform->finishStream();
		for (auto &c : s->prepConns)
			disconnect(c);
		m_streams.remove(id);
		delete s;
		emit destinationsChanged();
		if (m_streams.isEmpty() && !m_streamStarting) {
			m_stats.stop();
			emit streamingChanged(false);
		}
	} else if (id == "ls-record") {
		if (code != OBS_OUTPUT_SUCCESS)
			emit message(QStringLiteral("التسجيل: %1").arg(stopMessage(code, err)), true);
		else
			emit message(QStringLiteral("انحفظ التسجيل: %1").arg(QDir::toNativeSeparators(m_lastRecording)), false);
		m_record = nullptr;
		emit recordingChanged(false);
	} else if (id == "ls-replay") {
		m_replay = nullptr;
		emit replayChanged(false);
	} else if (id == "ls-virtualcam") {
		m_virtualCam = nullptr;
		emit virtualCamChanged(false);
	}
	releaseUnusedEncoders();
}

// ---------------------------------------------------------------- streaming

void OutputManager::startStreaming()
{
	if (streaming())
		return;
	m_attempt++;
	const QList<Platform *> targets = PlatformRegistry::get().active();
	if (targets.isEmpty()) {
		emit message(QStringLiteral("ما في ولا منصة مفعّلة. اربط حساب من الإعدادات ← الحسابات."), true);
		return;
	}

	StreamInfo info;
	info.title = Settings::get().text("stream/title", QStringLiteral("بث مباشر"));
	info.description = Settings::get().text("stream/description");
	info.privacy = Settings::get().text("stream/privacy", "public");

	m_failed.clear();
	m_streamStarting = true;
	m_pending = int(targets.size());
	emit streamingChanged(true);

	for (Platform *p : targets) {
		auto *s = new Stream();
		s->id = p->id();
		s->platform = p;
		s->canvas = p->canvas();
		s->state = DestState::Preparing;
		s->message = QStringLiteral("عم نجهّز البث…");
		m_streams.insert(s->id, s);
		const QString id = s->id;
		s->prepConns.append(connect(p, &Platform::prepared, this, [this, id](const StreamEndpoint &ep) { onPrepared(id, ep); }));
		s->prepConns.append(
			connect(p, &Platform::prepareFailed, this, [this, id](const QString &m) { onPrepareFailed(id, m); }));
	}
	emit destinationsChanged();
	int wait = 45000;
	for (Platform *p : targets)
		wait = std::max(wait, p->prepareTimeoutMs());
	m_prepareTimeout.start(wait);
	// Ask after every connection is in place (a key platform answers at once).
	for (Platform *p : targets)
		p->prepareStream(info);
}

void OutputManager::onPrepared(const QString &id, const StreamEndpoint &ep)
{
	Stream *s = m_streams.value(id);
	if (!s || s->state != DestState::Preparing)
		return;
	for (auto &c : s->prepConns)
		disconnect(c);
	s->prepConns.clear();
	if (!startStreamOutput(*s, ep)) {
		m_failed.insert(id, s->message);
		emit message(QStringLiteral("%1: %2").arg(s->platform->name(), s->message), true);
		s->platform->finishStream();
		m_streams.remove(id);
		delete s;
	}
	emit destinationsChanged();
	m_pending--;
	finishPreparing();
}

void OutputManager::onPrepareFailed(const QString &id, const QString &msg)
{
	Stream *s = m_streams.value(id);
	if (!s || s->state != DestState::Preparing)
		return;
	for (auto &c : s->prepConns)
		disconnect(c);
	m_failed.insert(id, msg);
	emit message(QStringLiteral("%1: %2").arg(s->platform->name(), msg), true);
	m_streams.remove(id);
	delete s;
	emit destinationsChanged();
	m_pending--;
	finishPreparing();
}

void OutputManager::finishPreparing()
{
	if (m_pending > 0)
		return;
	m_prepareTimeout.stop();
	m_streamStarting = false;
	if (m_streams.isEmpty()) {
		emit streamingChanged(false);
		releaseUnusedEncoders();
		return;
	}
	m_streamStartMs = nowMs();
	m_stats.start();
}

bool OutputManager::startStreamOutput(Stream &s, const StreamEndpoint &ep)
{
	obs_encoder_t *venc = videoEncoder(s.canvas);
	obs_encoder_t *aenc = audioEncoder();
	if (!venc || !aenc) {
		s.message = QStringLiteral("ما قدرنا نجهّز المرمّز.");
		return false;
	}

	OBSDataAutoRelease svcSettings = obs_data_create();
	obs_data_set_string(svcSettings, "server", ep.server.toUtf8().constData());
	obs_data_set_string(svcSettings, "key", ep.key.toUtf8().constData());
	obs_data_set_bool(svcSettings, "use_auth", false);
	s.service = obs_service_create("rtmp_custom", ("ls-service-" + s.id).toUtf8().constData(), svcSettings, nullptr);

	OBSDataAutoRelease outSettings = obs_data_create();
	if (Settings::get().flag("output/low_latency", false))
		obs_data_set_bool(outSettings, "low_latency_mode_enabled", true);
	s.output = obs_output_create("rtmp_output", (kStreamPrefix + s.id).toUtf8().constData(), outSettings, nullptr);
	if (!s.service || !s.output) {
		s.message = QStringLiteral("ما قدرنا نجهّز مخرج البث.");
		return false;
	}
	obs_output_set_video_encoder(s.output, venc);
	obs_output_set_audio_encoder(s.output, aenc, 0);
	obs_output_set_service(s.output, s.service);
	if (Settings::get().flag("output/reconnect", true))
		obs_output_set_reconnect_settings(s.output, Settings::get().integer("output/reconnect_retries", 20),
						  Settings::get().integer("output/reconnect_delay", 5));
	else
		obs_output_set_reconnect_settings(s.output, 0, 0);
	connectOutputSignals(s.output, s.id);

	s.state = DestState::Connecting;
	s.message = QStringLiteral("عم نتصل…");
	if (!obs_output_start(s.output)) {
		const QString err = QT_UTF8(obs_output_get_last_error(s.output));
		s.message = err.isEmpty() ? QStringLiteral("ما قدر يبلّش البث.") : err;
		return false;
	}
	return true;
}

void OutputManager::stopStreaming()
{
	m_prepareTimeout.stop();
	const QList<Stream *> streams = m_streams.values();
	for (Stream *s : streams) {
		if (s->output && obs_output_active(s->output)) {
			obs_output_stop(s->output); // "stop" signal cleans up
		} else {
			for (auto &c : s->prepConns)
				disconnect(c);
			if (s->state == DestState::Preparing) {
				Platform *p = s->platform;
				const int attempt = m_attempt;
				connect(
					p, &Platform::prepared, this,
					[this, p, attempt](const StreamEndpoint &) {
						if (attempt == m_attempt) // no newer «go live» since: nobody uses it
							p->finishStream();
					},
					Qt::SingleShotConnection);
			}
			m_streams.remove(s->id);
			delete s;
		}
	}
	m_pending = 0;
	m_streamStarting = false;
	emit destinationsChanged();
	if (m_streams.isEmpty()) {
		emit streamingChanged(false);
		releaseUnusedEncoders();
	}
}

QList<OutputManager::DestStatus> OutputManager::destinations() const
{
	QList<DestStatus> out;
	for (Platform *p : PlatformRegistry::get().active()) {
		DestStatus d;
		d.id = p->id();
		d.name = p->name();
		d.canvas = p->canvas();
		if (Stream *s = m_streams.value(p->id())) {
			d.state = s->state;
			d.message = s->message;
			d.kbps = s->kbps;
			if (s->output) {
				d.droppedFrames = obs_output_get_frames_dropped(s->output);
				d.totalFrames = obs_output_get_total_frames(s->output);
			}
		} else if (m_failed.contains(p->id())) {
			d.state = DestState::Failed;
			d.message = m_failed.value(p->id());
		}
		out.append(d);
	}
	return out;
}

qint64 OutputManager::streamSeconds() const
{
	return streaming() && m_streamStartMs ? (nowMs() - m_streamStartMs) / 1000 : 0;
}

qint64 OutputManager::recordSeconds() const
{
	return recording() && m_recordStartMs ? (nowMs() - m_recordStartMs) / 1000 : 0;
}

void OutputManager::tick()
{
	const qint64 t = nowMs();
	for (Stream *s : m_streams) {
		if (!s->output)
			continue;
		const uint64_t bytes = obs_output_get_total_bytes(s->output);
		if (s->lastBytesMs > 0 && t > s->lastBytesMs && bytes >= s->lastBytes)
			s->kbps = double(bytes - s->lastBytes) * 8.0 / double(t - s->lastBytesMs);
		s->lastBytes = bytes;
		s->lastBytesMs = t;
	}
	if (m_streams.isEmpty() && !recording())
		m_stats.stop();
	emit statsUpdated();
}

// ---------------------------------------------------------------- recording

QString OutputManager::recordingPath(const QString &ext) const
{
	QString dir = Settings::get().text("record/path", Settings::defaultRecordingDir());
	QDir().mkpath(dir);
	const QString name = QDateTime::currentDateTime().toString("yyyy-MM-dd hh-mm-ss");
	return QDir(dir).filePath(name + "." + ext);
}

static Canvas recordCanvas()
{
	return Settings::get().text("record/canvas", "wide") == "tall" ? Canvas::Tall : Canvas::Wide;
}

bool OutputManager::startRecording(QString &error)
{
	if (recording())
		return true;
	const Canvas c = recordCanvas();
	obs_encoder_t *venc = nullptr;
	// a second high-quality encode is only worth it on a hardware encoder;
	// on the CPU it would steal the time the live stream needs
	if (Settings::get().text("record/quality", "high") == "high" && hardwareEncoderAvailable()) {
		m_recordEnc = createVideoEncoder(c, true);
		venc = m_recordEnc;
	} else {
		venc = videoEncoder(c);
	}
	obs_encoder_t *aenc = audioEncoder();
	if (!venc || !aenc) {
		error = QStringLiteral("ما قدرنا نجهّز المرمّز.");
		releaseUnusedEncoders();
		return false;
	}

	const QString format = Settings::get().text("record/format", "mkv");
	const QString ext = format == "fmp4" ? "mp4" : format;
	m_lastRecording = recordingPath(ext);

	OBSDataAutoRelease settings = obs_data_create();
	obs_data_set_string(settings, "path", m_lastRecording.toUtf8().constData());
	if (format == "fmp4")
		obs_data_set_string(settings, "muxer_settings", "movflags=frag_keyframe+empty_moov+delay_moov");
	m_record = obs_output_create("ffmpeg_muxer", "ls-record", settings, nullptr);
	if (!m_record) {
		error = QStringLiteral("ما قدرنا نجهّز التسجيل.");
		releaseUnusedEncoders();
		return false;
	}
	obs_output_set_video_encoder(m_record, venc);
	obs_output_set_audio_encoder(m_record, aenc, 0);
	connectOutputSignals(m_record, "ls-record");
	if (!obs_output_start(m_record)) {
		error = QT_UTF8(obs_output_get_last_error(m_record));
		if (error.isEmpty())
			error = QStringLiteral("ما قدر يبلّش التسجيل. تأكد من مجلد التسجيل.");
		m_record = nullptr;
		releaseUnusedEncoders();
		return false;
	}
	m_recordStartMs = nowMs();
	m_stats.start();
	return true;
}

void OutputManager::stopRecording()
{
	if (m_record)
		obs_output_stop(m_record);
}

// ---------------------------------------------------------------- replay buffer

bool OutputManager::startReplay(QString &error)
{
	if (replayActive())
		return true;
	const Canvas c = recordCanvas();
	obs_encoder_t *venc = videoEncoder(c);
	obs_encoder_t *aenc = audioEncoder();
	if (!venc || !aenc) {
		error = QStringLiteral("ما قدرنا نجهّز المرمّز.");
		releaseUnusedEncoders();
		return false;
	}
	const QString dir = Settings::get().text("record/path", Settings::defaultRecordingDir());
	QDir().mkpath(dir);
	OBSDataAutoRelease settings = obs_data_create();
	obs_data_set_string(settings, "directory", dir.toUtf8().constData());
	obs_data_set_string(settings, "format", "Replay %CCYY-%MM-%DD %hh-%mm-%ss");
	obs_data_set_string(settings, "extension", "mkv");
	obs_data_set_int(settings, "max_time_sec", Settings::get().integer("record/replay_seconds", 30));
	obs_data_set_int(settings, "max_size_mb", 512);
	m_replay = obs_output_create("replay_buffer", "ls-replay", settings, nullptr);
	if (!m_replay) {
		error = QStringLiteral("ما قدرنا نجهّز الإعادة الفورية.");
		releaseUnusedEncoders();
		return false;
	}
	obs_output_set_video_encoder(m_replay, venc);
	obs_output_set_audio_encoder(m_replay, aenc, 0);
	connectOutputSignals(m_replay, "ls-replay");
	if (!obs_output_start(m_replay)) {
		error = QStringLiteral("ما قدر يبلّش الإعادة الفورية.");
		m_replay = nullptr;
		releaseUnusedEncoders();
		return false;
	}
	return true;
}

void OutputManager::stopReplay()
{
	if (m_replay)
		obs_output_stop(m_replay);
}

bool OutputManager::saveReplay()
{
	if (!replayActive())
		return false;
	calldata_t cd = {};
	proc_handler_t *ph = obs_output_get_proc_handler(m_replay);
	const bool ok = proc_handler_call(ph, "save", &cd);
	calldata_free(&cd);
	if (ok)
		emit message(QStringLiteral("انحفظت آخر %1 ثانية.").arg(Settings::get().integer("record/replay_seconds", 30)), false);
	return ok;
}

// ---------------------------------------------------------------- virtual camera

bool OutputManager::startVirtualCam(QString &error)
{
	if (virtualCamActive())
		return true;
	m_virtualCam = obs_output_create("virtualcam_output", "ls-virtualcam", nullptr, nullptr);
	if (!m_virtualCam) {
		error = QStringLiteral("الكاميرا الافتراضية مش متوفرة على هالجهاز.");
		return false;
	}
	connectOutputSignals(m_virtualCam, "ls-virtualcam");
	if (!obs_output_start(m_virtualCam)) {
		error = QT_UTF8(obs_output_get_last_error(m_virtualCam));
		if (error.isEmpty())
			error = QStringLiteral("ما قدرت تشتغل الكاميرا الافتراضية.");
		m_virtualCam = nullptr;
		return false;
	}
	return true;
}

void OutputManager::stopVirtualCam()
{
	if (m_virtualCam)
		obs_output_stop(m_virtualCam);
}

void OutputManager::shutdown()
{
	m_stats.stop();
	m_prepareTimeout.stop();
	for (Stream *s : m_streams) {
		if (s->output) {
			obs_output_force_stop(s->output);
			s->platform->finishStream();
		}
		delete s;
	}
	m_streams.clear();
	if (m_record)
		obs_output_force_stop(m_record);
	if (m_replay)
		obs_output_force_stop(m_replay);
	if (m_virtualCam)
		obs_output_force_stop(m_virtualCam);
	m_record = nullptr;
	m_replay = nullptr;
	m_virtualCam = nullptr;
	m_videoEnc[0] = nullptr;
	m_videoEnc[1] = nullptr;
	m_audioEnc = nullptr;
}
