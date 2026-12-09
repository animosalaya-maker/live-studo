#pragma once

#include "Platform.h"

// A destination the user links by pasting a server URL + stream key once
// (TikTok, Kick, Instagram, custom RTMP). The key is kept in TokenStore.
class KeyPlatform : public Platform {
	Q_OBJECT

public:
	struct Info {
		QString id;
		QString name;
		QString badge;
		QColor color;
		QString defaultServer; // empty = the user must type it
		QString help;          // where to find the key
		Canvas canvas = Canvas::Wide;
		int maxKbps = 0;   // 0 = no limit
		QString userLabel; // non-empty: the link dialog also asks for the account name (setting "username")
	};

	KeyPlatform(const Info &info, QObject *parent = nullptr);

	QString id() const override { return m_info.id; }
	QString name() const override { return m_info.name; }
	QString badge() const override { return m_info.badge; }
	QColor color() const override { return m_info.color; }
	LinkMethod method() const override { return LinkMethod::StreamKey; }
	Canvas defaultCanvas() const override { return m_info.canvas; }
	int maxVideoKbps() const override { return m_info.maxKbps; }

	bool isLinked() const override;
	QString accountName() const override;
	void link(QWidget *parent) override;
	void unlink() override;
	void prepareStream(const StreamInfo &info) override;

	QString server() const;
	QString help() const { return m_info.help; }
	bool needsServer() const { return m_info.defaultServer.isEmpty(); }
	void setCredentials(const QString &server, const QString &key);

private:
	Info m_info;
};
