#pragma once

#include "Platform.h"

#include <QList>

// Facebook Live via "Login for Devices" (no app secret in the app) and the
// Graph API live_videos edge. Streams to the user's profile or to a Page.
class Facebook : public Platform {
	Q_OBJECT

public:
	struct Target {
		QString id; // "me" or a Page id
		QString name;
	};

	using Platform::Platform;

	QString id() const override { return "facebook"; }
	QString name() const override { return QStringLiteral("فيسبوك"); }
	QString badge() const override { return "f"; }
	QColor color() const override { return QColor("#3b82f6"); }
	LinkMethod method() const override { return LinkMethod::Login; }
	int maxVideoKbps() const override { return 8000; }

	bool configured() const override;
	bool isLinked() const override;
	QString accountName() const override;
	void link(QWidget *parent) override;
	void unlink() override;
	void prepareStream(const StreamInfo &info) override;
	void cloudToken(std::function<void(const QString &)> ok, std::function<void(const QString &)> fail) override;
	void finishStream() override;

	QList<Target> targets() const;
	QString target() const { return setting("target", "me"); }
	void setTarget(const QString &id) { setSetting("target", id); }

private:
	QString appToken() const;
	QString tokenFor(const QString &targetId) const;
	void loadPages(const QString &userToken);
	DevicePoller *m_poller = nullptr;
	QString m_liveId;
	QString m_liveToken;
};
