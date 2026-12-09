#pragma once

#include "Platform.h"

// Twitch via the Device Code flow (public client: no secret in the app).
// On "Go live" it sets the channel title and reads the stream key.
class Twitch : public Platform {
	Q_OBJECT

public:
	using Platform::Platform;

	QString id() const override { return "twitch"; }
	QString name() const override { return QStringLiteral("تويتش"); }
	QString badge() const override { return "TW"; }
	QColor color() const override { return QColor("#9b5cff"); }
	LinkMethod method() const override { return LinkMethod::Login; }
	int maxVideoKbps() const override { return 6000; }

	bool configured() const override;
	bool isLinked() const override;
	QString accountName() const override;
	void link(QWidget *parent) override;
	void unlink() override;
	void prepareStream(const StreamInfo &info) override;
	void cloudToken(std::function<void(const QString &)> ok, std::function<void(const QString &)> fail) override
	{
		withToken(ok, fail);
	}

private:
	// fail == nullptr: report through prepareFailed (while going live)
	void withToken(std::function<void(const QString &token)> ok, std::function<void(const QString &)> fail = nullptr);
	QList<QPair<QByteArray, QByteArray>> auth(const QString &token) const;
	DevicePoller *m_poller = nullptr;
};
