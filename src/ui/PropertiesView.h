#pragma once

#include "obs/ObsRefs.h"

#include <QScrollArea>
#include <functional>

class QFormLayout;
class QWidget;

// Builds a form from libobs properties (any source, filter or transition) and
// writes every change back to the object's settings at once.
class PropertiesView : public QScrollArea {
	Q_OBJECT

public:
	using PropsFn = std::function<obs_properties_t *()>;
	using UpdateFn = std::function<void(obs_data_t *settings)>;

	PropertiesView(obs_data_t *settings, PropsFn props, UpdateFn update, QWidget *parent = nullptr);
	~PropertiesView() override;

	static PropertiesView *forSource(obs_source_t *src, QWidget *parent = nullptr);
	bool deferred() const;
	void apply(); // for objects that only update on "OK"

signals:
	void changed();

private:
	void rebuild();
	void scheduleRebuild();
	void addProperty(obs_property_t *p, QFormLayout *form);
	void modified(obs_property_t *p);
	QWidget *makeList(obs_property_t *p);
	QWidget *makePath(obs_property_t *p);
	QWidget *makeColor(obs_property_t *p, bool alpha);
	QWidget *makeFont(obs_property_t *p);
	QWidget *makeEditableList(obs_property_t *p);

	OBSData m_settings;
	PropsFn m_propsFn;
	UpdateFn m_update;
	obs_properties_t *m_props = nullptr;
	bool m_rebuildQueued = false;
	int m_scrollPos = 0;
};
