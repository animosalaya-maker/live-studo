#pragma once

#include "Platform.h"

// YouTube Live via the YouTube Data API v3 (OAuth, scope "youtube").
// On "Go live" it creates a broadcast + stream, binds them and returns the
// RTMPS ingest address. enableAutoStart/Stop make YouTube go live when data
// arrives and end the broadcast when the stream stops.
class YouTube : public Platform {
	Q_OBJECT

public:
	using Platform::Platform;

	QString id() const override { return "youtube"; }
	QString name() const override { return QStringLiteral("يوتيوب"); }
	QString badge() const override { return "YT"; }
	QColor color() const override { return QColor("#ff3b3b"); }
	LinkMethod method() const override { return LinkMethod::Login; }

	bool configured() const override;
	bool isLinked() const override;
	QString accountName() const override;
	void link(QWidget *parent) override;
	void unlink() override;
	void prepareStream(const StreamInfo &info) override;

private:
	void withToken(std::function<void(const QString &token)> ok);
	QList<QPair<QByteArray, QByteArray>> auth(const QString &token) const;
	QString m_broadcastId;
};
