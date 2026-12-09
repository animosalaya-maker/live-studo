#include "ObsCore.h"

#include "app/Settings.h"

#include <QDir>
#include <QGuiApplication>
#include <QMetaObject>
#include <algorithm>
#include <cstring>

#if defined(__linux__)
#include <obs-nix-platform.h>
#endif

static const int kFirstAudioChannel = 1;
static const int kLastAudioChannel = 5;
static const char *kTallSuffix = " [9:16]";

ObsCore &ObsCore::get()
{
	static ObsCore core;
	return core;
}

const char *ObsCore::desktopAudioId()
{
#ifdef _WIN32
	return "wasapi_output_capture";
#elif defined(__APPLE__)
	return "coreaudio_output_capture";
#else
	return "pulse_output_capture";
#endif
}

const char *ObsCore::micAudioId()
{
#ifdef _WIN32
	return "wasapi_input_capture";
#elif defined(__APPLE__)
	return "coreaudio_input_capture";
#else
	return "pulse_input_capture";
#endif
}

static bool parseSize(const QString &s, uint32_t &w, uint32_t &h)
{
	const QStringList parts = s.toLower().replace(QChar(0x00D7), 'x').split('x');
	if (parts.size() != 2)
		return false;
	bool ok1 = false, ok2 = false;
	const uint32_t pw = parts[0].trimmed().toUInt(&ok1);
	const uint32_t ph = parts[1].trimmed().toUInt(&ok2);
	if (!ok1 || !ok2 || pw < 16 || ph < 16)
		return false;
	w = pw;
	h = ph;
	return true;
}

CanvasSize ObsCore::canvasSize(Canvas c) const
{
	Settings &s = Settings::get();
	CanvasSize sz{};
	if (c == Canvas::Wide) {
		sz = {1920, 1080, 1920, 1080};
		parseSize(s.text("video/wide_base", "1920x1080"), sz.baseW, sz.baseH);
		parseSize(s.text("video/wide_out", "1920x1080"), sz.outW, sz.outH);
	} else {
		sz = {1080, 1920, 1080, 1920};
		parseSize(s.text("video/tall_base", "1080x1920"), sz.baseW, sz.baseH);
		parseSize(s.text("video/tall_out", "1080x1920"), sz.outW, sz.outH);
	}
	return sz;
}

// Plugins written for the OBS Studio window itself (they call the OBS
// frontend API, which live.studio does not provide) must not be loaded.
static const char *kFrontendOnlyModules[] = {
	"frontend-tools", "obs-websocket", "decklink-output-ui", "decklink-captions", "aja-output-ui", "obs-vst3-ui",
};

static void loadModule(void *, const obs_module_info2 *info)
{
	for (const char *skip : kFrontendOnlyModules)
		if (strcmp(info->name, skip) == 0) {
			blog(LOG_INFO, "[live.studio] skipping UI-only module '%s'", info->name);
			return;
		}
	obs_module_t *module = nullptr;
	const int ret = obs_open_module(&module, info->bin_path, info->data_path);
	if (ret != MODULE_SUCCESS) {
		blog(LOG_WARNING, "[live.studio] failed to open module '%s' (%d)", info->name, ret);
		return;
	}
	if (!obs_init_module(module))
		blog(LOG_WARNING, "[live.studio] failed to initialize module '%s'", info->name);
}

void ObsCore::loadModules()
{
	obs_find_modules2(loadModule, nullptr);
}

bool ObsCore::startup(QString &error)
{
	if (m_started)
		return true;

#if defined(__linux__)
	if (auto *x11 = qApp->nativeInterface<QNativeInterface::QX11Application>()) {
		obs_set_nix_platform(OBS_NIX_PLATFORM_X11_EGL);
		obs_set_nix_platform_display(x11->display());
	}
#endif

	const QString locale = Settings::get().text("app/language", "ar-SA");
	const QString obsConfig = Settings::configDir() + "/obs";
	QDir().mkpath(obsConfig);

	if (!obs_startup(locale.toUtf8().constData(), obsConfig.toUtf8().constData(), nullptr)) {
		error = QStringLiteral("تعذّر تشغيل محرك البث (obs_startup).");
		return false;
	}
	m_started = true;

	obs_audio_info ai{};
	ai.samples_per_sec = Settings::get().integer("audio/sample_rate", 48000);
	ai.speakers = Settings::get().text("audio/channels", "stereo") == "mono" ? SPEAKERS_MONO : SPEAKERS_STEREO;
	if (!obs_reset_audio(&ai)) {
		error = QStringLiteral("تعذّر تشغيل الصوت.");
		return false;
	}

	if (!resetVideo()) {
		error = QStringLiteral("تعذّر تشغيل الفيديو. تأكد إن تعريف كرت الشاشة محدّث.");
		return false;
	}

	loadModules();
	obs_log_loaded_modules();
	obs_post_load_modules();

	m_tallView = obs_view_create();

	m_transitionId = Settings::get().text("transition/id", "fade_transition");
	m_transitionMs = Settings::get().integer("transition/duration", 300);
	applyTransition();

	if (!loadCollection())
		createDefaultCollection();

	m_mode = CanvasMode(std::clamp(Settings::get().integer("video/canvas_mode", 0), 0, 2));
	return true;
}

void ObsCore::shutdown()
{
	if (!m_started)
		return;
	saveCollection();

	for (int ch = 0; ch < MAX_CHANNELS; ch++)
		obs_set_output_source(ch, nullptr);
	if (m_tallView) {
		obs_view_set_source(m_tallView, 0, nullptr);
		releaseTallVideo();
		obs_view_destroy(m_tallView);
		m_tallView = nullptr;
	}
	m_scenes.clear();
	m_transition = nullptr;
	m_tallTransition = nullptr;

	obs_shutdown();
	m_started = false;
}

bool ObsCore::resetVideo()
{
	const CanvasSize wide = canvasSize(Canvas::Wide);
	m_fpsNum = uint32_t(std::clamp(Settings::get().integer("video/fps", 60), 10, 240));

	obs_video_info ovi{};
#ifdef _WIN32
	ovi.graphics_module = "libobs-d3d11";
#else
	ovi.graphics_module = "libobs-opengl";
#endif
	ovi.fps_num = m_fpsNum;
	ovi.fps_den = 1;
	ovi.base_width = wide.baseW;
	ovi.base_height = wide.baseH;
	ovi.output_width = wide.outW;
	ovi.output_height = wide.outH;
	ovi.output_format = VIDEO_FORMAT_NV12;
	ovi.colorspace = VIDEO_CS_709;
	ovi.range = VIDEO_RANGE_PARTIAL;
	ovi.adapter = 0;
	ovi.gpu_conversion = true;
	const QString scale = Settings::get().text("video/scale", "lanczos");
	ovi.scale_type = scale == "bilinear" ? OBS_SCALE_BILINEAR
			 : scale == "bicubic"  ? OBS_SCALE_BICUBIC
					       : OBS_SCALE_LANCZOS;

	const int ret = obs_reset_video(&ovi);
	if (ret != OBS_VIDEO_SUCCESS) {
		blog(LOG_ERROR, "[live.studio] obs_reset_video failed: %d", ret);
		return false;
	}
	return true;
}

void ObsCore::setCanvasMode(CanvasMode m)
{
	if (m_mode == m)
		return;
	m_mode = m;
	Settings::get().setValue("video/canvas_mode", int(m));
	emit canvasModeChanged(m);
}

video_t *ObsCore::tallVideo()
{
	if (m_tallVideo || !m_tallView)
		return m_tallVideo;
	obs_video_info ovi{};
	obs_get_video_info(&ovi);
	const CanvasSize tall = canvasSize(Canvas::Tall);
	ovi.base_width = tall.baseW;
	ovi.base_height = tall.baseH;
	ovi.output_width = tall.outW;
	ovi.output_height = tall.outH;
	m_tallVideo = obs_view_add2(m_tallView, &ovi);
	return m_tallVideo;
}

void ObsCore::releaseTallVideo()
{
	if (m_tallVideo && m_tallView)
		obs_view_remove(m_tallView);
	m_tallVideo = nullptr;
}

// ---------------------------------------------------------------- scenes

QString ObsCore::sceneName(int i) const
{
	if (i < 0 || i >= sceneCount())
		return {};
	return QT_UTF8(obs_source_get_name(m_scenes[size_t(i)].wide));
}

obs_scene_t *ObsCore::scene(int i, Canvas c) const
{
	if (i < 0 || i >= sceneCount())
		return nullptr;
	const ScenePair &p = m_scenes[size_t(i)];
	return obs_scene_from_source(c == Canvas::Wide ? p.wide : p.tall);
}

void ObsCore::onSceneItemChange(void *, calldata_t *)
{
	QMetaObject::invokeMethod(
		&ObsCore::get(), [] { emit ObsCore::get().sourcesChanged(); }, Qt::QueuedConnection);
}

void ObsCore::connectSceneSignals(obs_source_t *sceneSource)
{
	signal_handler_t *sh = obs_source_get_signal_handler(sceneSource);
	for (const char *sig : {"item_add", "item_remove", "reorder", "refresh", "item_visible"})
		signal_handler_connect(sh, sig, onSceneItemChange, this);
}

int ObsCore::addScene(const QString &name)
{
	QString n = uniqueSourceName(name);
	OBSSceneAutoRelease wide = obs_scene_create(n.toUtf8().constData());
	OBSSceneAutoRelease tall = obs_scene_create((n + kTallSuffix).toUtf8().constData());
	if (!wide || !tall)
		return -1;
	ScenePair p{obs_scene_get_source(wide), obs_scene_get_source(tall)};
	connectSceneSignals(p.wide);
	connectSceneSignals(p.tall);
	m_scenes.push_back(p);
	emit scenesChanged();
	setCurrentScene(sceneCount() - 1);
	return sceneCount() - 1;
}

void ObsCore::removeScene(int i)
{
	if (i < 0 || i >= sceneCount() || sceneCount() <= 1)
		return;
	obs_source_remove(m_scenes[size_t(i)].wide);
	obs_source_remove(m_scenes[size_t(i)].tall);
	m_scenes.erase(m_scenes.begin() + i);
	emit scenesChanged();
	setCurrentScene(std::min(i, sceneCount() - 1));
}

void ObsCore::renameScene(int i, const QString &name)
{
	if (i < 0 || i >= sceneCount() || name.trimmed().isEmpty())
		return;
	const QString n = name.trimmed();
	if (n == sceneName(i))
		return;
	const QString unique = uniqueSourceName(n);
	obs_source_set_name(m_scenes[size_t(i)].wide, unique.toUtf8().constData());
	obs_source_set_name(m_scenes[size_t(i)].tall, (unique + kTallSuffix).toUtf8().constData());
	emit scenesChanged();
}

void ObsCore::moveScene(int from, int to)
{
	if (from < 0 || to < 0 || from >= sceneCount() || to >= sceneCount() || from == to)
		return;
	ScenePair p = m_scenes[size_t(from)];
	m_scenes.erase(m_scenes.begin() + from);
	m_scenes.insert(m_scenes.begin() + to, p);
	if (m_current == from)
		m_current = to;
	else if (from < m_current && to >= m_current)
		m_current--;
	else if (from > m_current && to <= m_current)
		m_current++;
	emit scenesChanged();
}

void ObsCore::setCurrentScene(int i)
{
	if (i < 0 || i >= sceneCount())
		return;
	const bool first = m_current < 0;
	m_current = i;
	const ScenePair &p = m_scenes[size_t(i)];
	if (first || m_transitionId == "cut_transition") {
		obs_transition_set(m_transition, p.wide);
		obs_transition_set(m_tallTransition, p.tall);
	} else {
		obs_transition_start(m_transition, OBS_TRANSITION_MODE_AUTO, uint32_t(m_transitionMs), p.wide);
		obs_transition_start(m_tallTransition, OBS_TRANSITION_MODE_AUTO, uint32_t(m_transitionMs), p.tall);
	}
	emit currentSceneChanged(i);
	emit sourcesChanged();
	emit audioSourcesChanged();
}

// ---------------------------------------------------------------- transition

void ObsCore::setTransition(const QString &id, int durationMs)
{
	m_transitionMs = std::clamp(durationMs, 0, 20000);
	Settings::get().setValue("transition/duration", m_transitionMs);
	if (id != m_transitionId) {
		m_transitionId = id;
		Settings::get().setValue("transition/id", id);
		applyTransition();
	}
}

void ObsCore::applyTransition()
{
	OBSSourceAutoRelease tr = obs_source_create_private(m_transitionId.toUtf8().constData(), "transition", nullptr);
	if (!tr) {
		m_transitionId = "fade_transition";
		tr = obs_source_create_private("fade_transition", "transition", nullptr);
	}
	OBSSourceAutoRelease trTall = obs_source_create_private(m_transitionId.toUtf8().constData(), "transition-tall", nullptr);
	if (m_current >= 0 && m_current < sceneCount()) {
		obs_transition_set(tr, m_scenes[size_t(m_current)].wide);
		obs_transition_set(trTall, m_scenes[size_t(m_current)].tall);
	}
	obs_set_output_source(0, tr);
	if (m_tallView)
		obs_view_set_source(m_tallView, 0, trTall);
	m_transition = obs_source_get_ref(tr);
	m_tallTransition = obs_source_get_ref(trTall);
}

// ---------------------------------------------------------------- sources

QString ObsCore::uniqueSourceName(const QString &base) const
{
	QString name = base.trimmed().isEmpty() ? QStringLiteral("مصدر") : base.trimmed();
	QString candidate = name;
	for (int n = 2;; n++) {
		OBSSourceAutoRelease existing = obs_get_source_by_name(candidate.toUtf8().constData());
		if (!existing)
			return candidate;
		candidate = name + ' ' + QString::number(n);
	}
}

void ObsCore::fitItem(obs_sceneitem_t *item, Canvas c, bool stretch)
{
	const CanvasSize sz = canvasSize(c);
	vec2 pos{};
	vec2_set(&pos, 0.0f, 0.0f);
	vec2 bounds{};
	vec2_set(&bounds, float(sz.baseW), float(sz.baseH));
	vec2 scale{};
	vec2_set(&scale, 1.0f, 1.0f);
	obs_sceneitem_defer_update_begin(item);
	obs_sceneitem_set_alignment(item, OBS_ALIGN_LEFT | OBS_ALIGN_TOP);
	obs_sceneitem_set_rot(item, 0.0f);
	obs_sceneitem_set_scale(item, &scale);
	obs_sceneitem_set_pos(item, &pos);
	obs_sceneitem_set_bounds_type(item, stretch ? OBS_BOUNDS_STRETCH : OBS_BOUNDS_SCALE_INNER);
	obs_sceneitem_set_bounds_alignment(item, OBS_ALIGN_CENTER);
	obs_sceneitem_set_bounds(item, &bounds);
	obs_sceneitem_defer_update_end(item);
}

static bool hasVideo(obs_source_t *src)
{
	return (obs_source_get_output_flags(src) & OBS_SOURCE_VIDEO) != 0;
}

// A colour source is a flat fill: letterboxing it inside the tall canvas
// (it defaults to the wide canvas' size) would leave black bars, so it is
// stretched to the whole canvas instead.
static bool isBackgroundFill(obs_source_t *src)
{
	const char *id = obs_source_get_unversioned_id(src);
	return id && strcmp(id, "color_source") == 0;
}

void ObsCore::addExistingSource(obs_source_t *source)
{
	if (!source || m_current < 0)
		return;
	for (Canvas c : {Canvas::Wide, Canvas::Tall}) {
		obs_sceneitem_t *item = obs_scene_add(scene(m_current, c), source);
		if (item && hasVideo(source))
			fitItem(item, c, isBackgroundFill(source));
	}
	emit sourcesChanged();
	emit audioSourcesChanged();
}

obs_source_t *ObsCore::addSource(const char *typeId, const QString &name, obs_data_t *settings)
{
	if (m_current < 0)
		return nullptr;
	const QString unique = uniqueSourceName(name);
	OBSSourceAutoRelease src = obs_source_create(typeId, unique.toUtf8().constData(), settings, nullptr);
	if (!src)
		return nullptr;
	if (isMicType(typeId) && Settings::get().flag("audio/enhance_mic", true))
		enhanceVoice(src);
	addExistingSource(src);
	return src.Get(); // kept alive by the scenes it was added to
}

void ObsCore::removeSceneItem(obs_sceneitem_t *item)
{
	if (!item || m_current < 0)
		return;
	obs_source_t *src = obs_sceneitem_get_source(item);
	for (Canvas c : {Canvas::Wide, Canvas::Tall}) {
		std::vector<obs_sceneitem_t *> found;
		for (obs_sceneitem_t *it : itemsOf(scene(m_current, c)))
			if (obs_sceneitem_get_source(it) == src)
				found.push_back(it);
		for (obs_sceneitem_t *it : found)
			obs_sceneitem_remove(it);
	}
	emit sourcesChanged();
	emit audioSourcesChanged();
}

std::vector<obs_sceneitem_t *> ObsCore::itemsOf(obs_scene_t *sc)
{
	std::vector<obs_sceneitem_t *> out;
	if (!sc)
		return out;
	obs_scene_enum_items(
		sc,
		[](obs_scene_t *, obs_sceneitem_t *it, void *p) {
			static_cast<std::vector<obs_sceneitem_t *> *>(p)->push_back(it);
			return true;
		},
		&out);
	std::reverse(out.begin(), out.end());
	return out;
}

std::vector<obs_sceneitem_t *> ObsCore::items(Canvas c) const
{
	return itemsOf(scene(m_current, c));
}

// ---------------------------------------------------------------- audio

std::vector<obs_source_t *> ObsCore::globalAudio() const
{
	std::vector<obs_source_t *> out;
	for (int ch = kFirstAudioChannel; ch <= kLastAudioChannel; ch++) {
		obs_source_t *src = obs_get_output_source(ch);
		if (src) {
			out.push_back(src);
			obs_source_release(src); // the output channel keeps it alive
		}
	}
	return out;
}

bool ObsCore::isMicType(const char *typeId)
{
	return typeId && (strcmp(typeId, micAudioId()) == 0 || strcmp(typeId, "alsa_input_capture") == 0 ||
			  strcmp(typeId, "jack_input_client") == 0);
}

static bool hasFilterOfType(obs_source_t *source, const char *unversionedId)
{
	struct Search {
		const char *id;
		bool found;
	} search{unversionedId, false};
	obs_source_enum_filters(
		source,
		[](obs_source_t *, obs_source_t *filter, void *param) {
			auto *s = static_cast<Search *>(param);
			const char *id = obs_source_get_unversioned_id(filter);
			if (id && strcmp(id, s->id) == 0)
				s->found = true;
		},
		&search);
	return search.found;
}

int ObsCore::enhanceVoice(obs_source_t *source)
{
	if (!source)
		return 0;
	struct Step {
		const char *unversioned;
		const char *id;
		const char *name;
		void (*fill)(obs_data_t *);
	};
	const Step steps[] = {
		{"noise_suppress_filter", "noise_suppress_filter_v2", "إزالة الضجيج",
		 [](obs_data_t *s) {
			 obs_data_set_string(s, "method", "rnnoise"); // learned model: keeps the voice, drops fans and keyboards
		 }},
		{"compressor_filter", "compressor_filter", "موازنة الصوت",
		 [](obs_data_t *s) {
			 obs_data_set_double(s, "ratio", 4.0);
			 obs_data_set_double(s, "threshold", -20.0);
			 obs_data_set_int(s, "attack_time", 6);
			 obs_data_set_int(s, "release_time", 60);
			 obs_data_set_double(s, "output_gain", 4.0);
		 }},
		{"limiter_filter", "limiter_filter", "منع التشويش",
		 [](obs_data_t *s) {
			 obs_data_set_double(s, "threshold", -3.0);
			 obs_data_set_int(s, "release_time", 60);
		 }},
	};
	int added = 0;
	for (const Step &st : steps) {
		if (hasFilterOfType(source, st.unversioned))
			continue;
		OBSDataAutoRelease settings = obs_data_create();
		st.fill(settings);
		OBSSourceAutoRelease filter = obs_source_create_private(st.id, st.name, settings);
		if (!filter)
			continue;
		obs_source_filter_add(source, filter);
		added++;
	}
	return added;
}

obs_source_t *ObsCore::addGlobalAudio(const char *typeId, const QString &name, const char *deviceId)
{
	for (int ch = kFirstAudioChannel; ch <= kLastAudioChannel; ch++) {
		obs_source_t *existing = obs_get_output_source(ch);
		if (existing) {
			obs_source_release(existing);
			continue;
		}
		OBSDataAutoRelease settings = obs_data_create();
		obs_data_set_string(settings, "device_id", deviceId);
		OBSSourceAutoRelease src = obs_source_create(typeId, uniqueSourceName(name).toUtf8().constData(), settings, nullptr);
		if (!src)
			return nullptr;
		obs_set_output_source(ch, src);
		if (isMicType(typeId) && Settings::get().flag("audio/enhance_mic", true))
			enhanceVoice(src);
		emit audioSourcesChanged();
		return src.Get();
	}
	return nullptr; // all global channels used
}

void ObsCore::removeGlobalAudio(obs_source_t *source)
{
	for (int ch = kFirstAudioChannel; ch <= kLastAudioChannel; ch++) {
		obs_source_t *src = obs_get_output_source(ch);
		if (src == source) {
			obs_source_release(src);
			obs_source_remove(source);
			obs_set_output_source(ch, nullptr);
			emit audioSourcesChanged();
			return;
		}
		obs_source_release(src);
	}
	// Not global: it is a scene source; remove it from the current scene.
	for (obs_sceneitem_t *it : items(Canvas::Wide))
		if (obs_sceneitem_get_source(it) == source) {
			removeSceneItem(it);
			return;
		}
}

std::vector<obs_source_t *> ObsCore::mixerSources() const
{
	std::vector<obs_source_t *> out = globalAudio();
	for (obs_sceneitem_t *it : items(Canvas::Wide)) {
		obs_source_t *src = obs_sceneitem_get_source(it);
		if ((obs_source_get_output_flags(src) & OBS_SOURCE_AUDIO) &&
		    std::find(out.begin(), out.end(), src) == out.end())
			out.push_back(src);
	}
	return out;
}

// ---------------------------------------------------------------- persistence

static QString collectionPath()
{
	return Settings::configDir() + "/scenes.json";
}

void ObsCore::saveCollection()
{
	if (!m_started || m_scenes.empty())
		return;
	OBSDataAutoRelease root = obs_data_create();
	OBSDataArrayAutoRelease sources = obs_save_sources();
	obs_data_set_array(root, "sources", sources);

	OBSDataArrayAutoRelease order = obs_data_array_create();
	for (const ScenePair &p : m_scenes) {
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_string(item, "wide", obs_source_get_name(p.wide));
		obs_data_set_string(item, "tall", obs_source_get_name(p.tall));
		obs_data_array_push_back(order, item);
	}
	obs_data_set_array(root, "scene_order", order);
	obs_data_set_int(root, "current", m_current);

	OBSDataArrayAutoRelease audio = obs_data_array_create();
	for (int ch = kFirstAudioChannel; ch <= kLastAudioChannel; ch++) {
		OBSSourceAutoRelease src = obs_get_output_source(ch);
		if (!src)
			continue;
		OBSDataAutoRelease item = obs_data_create();
		obs_data_set_int(item, "channel", ch);
		obs_data_set_string(item, "name", obs_source_get_name(src));
		obs_data_array_push_back(audio, item);
	}
	obs_data_set_array(root, "global_audio", audio);

	if (obs_data_save_json_safe(root, collectionPath().toUtf8().constData(), "tmp", "bak"))
		emit collectionSaved();
}

bool ObsCore::loadCollection()
{
	OBSDataAutoRelease root = obs_data_create_from_json_file_safe(collectionPath().toUtf8().constData(), "bak");
	if (!root)
		return false;

	// obs_load_sources() drops its own references once it returns, so any
	// source nothing else holds (every scene, for one) would be destroyed
	// before we could look it up. Keep a reference to each until the scene
	// pairs below have taken theirs.
	std::vector<OBSSource> loaded;
	OBSDataArrayAutoRelease sources = obs_data_get_array(root, "sources");
	obs_load_sources(
		sources,
		[](void *param, obs_source_t *source) {
			static_cast<std::vector<OBSSource> *>(param)->emplace_back(source);
		},
		&loaded);

	OBSDataArrayAutoRelease order = obs_data_get_array(root, "scene_order");
	const size_t n = obs_data_array_count(order);
	for (size_t i = 0; i < n; i++) {
		OBSDataAutoRelease item = obs_data_array_item(order, i);
		OBSSourceAutoRelease wide = obs_get_source_by_name(obs_data_get_string(item, "wide"));
		OBSSourceAutoRelease tall = obs_get_source_by_name(obs_data_get_string(item, "tall"));
		if (!wide || !obs_scene_from_source(wide))
			continue;
		if (!tall) {
			OBSSceneAutoRelease created =
				obs_scene_create((QT_UTF8(obs_source_get_name(wide)) + kTallSuffix).toUtf8().constData());
			tall = obs_source_get_ref(obs_scene_get_source(created));
		}
		ScenePair p{wide.Get(), tall.Get()};
		connectSceneSignals(p.wide);
		connectSceneSignals(p.tall);
		m_scenes.push_back(p);
	}

	OBSDataArrayAutoRelease audio = obs_data_get_array(root, "global_audio");
	for (size_t i = 0, c = obs_data_array_count(audio); i < c; i++) {
		OBSDataAutoRelease item = obs_data_array_item(audio, i);
		OBSSourceAutoRelease src = obs_get_source_by_name(obs_data_get_string(item, "name"));
		const int ch = int(obs_data_get_int(item, "channel"));
		if (src && ch >= kFirstAudioChannel && ch <= kLastAudioChannel)
			obs_set_output_source(ch, src);
	}

	if (m_scenes.empty())
		return false;
	setCurrentScene(std::clamp(int(obs_data_get_int(root, "current")), 0, sceneCount() - 1));
	emit scenesChanged();
	return true;
}

void ObsCore::createDefaultCollection()
{
	addScene(QStringLiteral("المشهد 1"));
	addGlobalAudio(desktopAudioId(), QStringLiteral("صوت الكمبيوتر"));
	addGlobalAudio(micAudioId(), QStringLiteral("المايك"));
}
