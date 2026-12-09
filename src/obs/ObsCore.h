#pragma once

#include "ObsRefs.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <vector>

// The two canvases live.studio can produce at the same time.
enum class Canvas { Wide = 0, Tall = 1 };

// Which canvases are shown in the preview and produced for outputs.
enum class CanvasMode { Wide = 0, Tall = 1, Dual = 2 };

struct CanvasSize {
	uint32_t baseW, baseH;   // the canvas sources are arranged on
	uint32_t outW, outH;     // what gets encoded
};

// One "scene" in the UI = a pair of libobs scenes: one 16:9, one 9:16.
// A source added to a scene is placed in both, with its own position in each.
struct ScenePair {
	OBSSource wide;
	OBSSource tall;
};

// Owns libobs: start-up, video/audio, scenes, sources, global audio.
// Everything here runs on the UI thread unless noted.
class ObsCore : public QObject {
	Q_OBJECT

public:
	static ObsCore &get();

	bool startup(QString &error);
	void shutdown();

	// ---- video ----------------------------------------------------------
	bool resetVideo(); // re-reads Settings; fails if an output is active
	CanvasSize canvasSize(Canvas c) const;
	uint32_t fpsNum() const { return m_fpsNum; }
	CanvasMode canvasMode() const { return m_mode; }
	void setCanvasMode(CanvasMode m);
	obs_view_t *tallView() const { return m_tallView; }
	// Video pipeline for the 9:16 canvas (created on demand for encoders).
	video_t *tallVideo();
	void releaseTallVideo();

	// ---- scenes ---------------------------------------------------------
	int sceneCount() const { return int(m_scenes.size()); }
	QString sceneName(int i) const;
	int currentScene() const { return m_current; }
	void setCurrentScene(int i);
	int addScene(const QString &name);
	void removeScene(int i);
	void renameScene(int i, const QString &name);
	void moveScene(int from, int to);
	obs_scene_t *scene(int i, Canvas c) const;

	// ---- sources --------------------------------------------------------
	// Creates the source, adds it to both canvases of the current scene and
	// fits it to each canvas. Returns nullptr on failure.
	obs_source_t *addSource(const char *typeId, const QString &name, obs_data_t *settings = nullptr);
	void addExistingSource(obs_source_t *source);
	void removeSceneItem(obs_sceneitem_t *item);
	// Items of the current scene on one canvas, top-most first.
	std::vector<obs_sceneitem_t *> items(Canvas c) const;
	static std::vector<obs_sceneitem_t *> itemsOf(obs_scene_t *scene); // top-most first
	void fitItem(obs_sceneitem_t *item, Canvas c, bool stretch = false);
	QString uniqueSourceName(const QString &base) const;

	// ---- audio ----------------------------------------------------------
	// Global audio devices (desktop audio, mics...) on output channels 1..5.
	std::vector<obs_source_t *> globalAudio() const;
	// Voice chain for a microphone: noise suppression (RNNoise), compressor,
	// limiter. Filters it already has are left alone. Returns how many were added.
	static int enhanceVoice(obs_source_t *source);
	static bool isMicType(const char *typeId);
	obs_source_t *addGlobalAudio(const char *typeId, const QString &name, const char *deviceId = "default");
	void removeGlobalAudio(obs_source_t *source);
	// Audio sources the mixer should show: global + current scene sources with audio.
	std::vector<obs_source_t *> mixerSources() const;

	// ---- transition -----------------------------------------------------
	QString transitionId() const { return m_transitionId; }
	int transitionDurationMs() const { return m_transitionMs; }
	void setTransition(const QString &id, int durationMs);

	// ---- persistence ----------------------------------------------------
	void saveCollection();
	bool loadCollection();

	// Helpers for platform-specific type ids.
	static const char *desktopAudioId();
	static const char *micAudioId();

signals:
	void scenesChanged();
	void currentSceneChanged(int index);
	void sourcesChanged();
	void audioSourcesChanged();
	void canvasModeChanged(CanvasMode m);
	void collectionSaved(); // scenes.json was written

private:
	ObsCore() = default;
	void createDefaultCollection();
	void loadModules();
	void applyTransition();
	void connectSceneSignals(obs_source_t *sceneSource);
	static void onSceneItemChange(void *data, calldata_t *cd);

	std::vector<ScenePair> m_scenes;
	int m_current = -1;
	OBSSourceAutoRelease m_transition;
	OBSSourceAutoRelease m_tallTransition;
	QString m_transitionId = "fade_transition";
	int m_transitionMs = 300;
	obs_view_t *m_tallView = nullptr;
	video_t *m_tallVideo = nullptr;
	CanvasMode m_mode = CanvasMode::Wide;
	uint32_t m_fpsNum = 60;
	bool m_started = false;
};
