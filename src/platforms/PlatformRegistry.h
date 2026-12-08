#pragma once

#include "Platform.h"

#include <QList>

// All destinations live.studio knows, in display order.
class PlatformRegistry {
public:
	static PlatformRegistry &get();

	const QList<Platform *> &all() const { return m_platforms; }
	Platform *byId(const QString &id) const;
	// Linked + enabled destinations, i.e. where "Start streaming" goes.
	QList<Platform *> active() const;

private:
	PlatformRegistry();
	QList<Platform *> m_platforms;
};
