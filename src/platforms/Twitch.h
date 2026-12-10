#pragma once

#include "Platform.h"

class QSslSocket;
class QTimer;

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
	void checkLink() override;
	void prepareStream(const StreamInfo &info) override;
	void finishStream() override;

	int chatCaps() const override { return ChatRead | ChatSend | ChatReply | ChatDelete | ChatBan | ChatTimeout; }
	void sendChat(const QString &text, const ChatMessage &replyTo) override;
	void deleteChat(const ChatMessage &m) override;
	void banChat(const ChatMessage &m, int seconds) override;

private:
	// fail: where an error goes (default: prepareFailed)
	void withToken(std::function<void(const QString &token)> ok, std::function<void(const QString &)> fail = {});
	QList<QPair<QByteArray, QByteArray>> auth(const QString &token) const;
	// chat is read anonymously over Twitch's IRC (no extra permission);
	// sending and moderating go through the Helix API as the streamer
	void startChat();
	void stopChat();
	void connectChat();
	void onChatLine(const QByteArray &line);
	void chatAction(const QByteArray &verb, const QString &url, const QJsonObject &body, const QString &failText,
			std::function<void()> done);
	DevicePoller *m_poller = nullptr;
	QSslSocket *m_irc = nullptr;
	QTimer *m_ircRetry = nullptr;
	QByteArray m_ircBuffer;
	QString m_channel; // login name, lower case
	bool m_chatWanted = false;
};
