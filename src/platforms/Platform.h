#pragma once

#include "auth/OAuth.h"
#include "obs/ObsCore.h"

#include <QColor>
#include <QDateTime>
#include <QObject>
#include <QString>

class QWidget;

// Where libobs should send one stream.
struct StreamEndpoint {
	QString server;
	QString key;
};

// What the user typed for this broadcast (Settings > Stream).
struct StreamInfo {
	QString title;
	QString description;
	QString privacy; // youtube: public | unlisted | private
};

// One comment from a live stream's chat.
struct ChatMessage {
	QString platform; // Platform::id()
	QString id;       // the platform's message id (to delete or reply to it)
	QString authorId; // the platform's user id (to ban)
	QString author;
	QString text;
	QDateTime time;
	bool owner = false; // the streamer's own channel
	bool mod = false;   // a moderator of the chat
};

// What a platform's chat can do from the app (Platform::chatCaps()).
enum ChatCap {
	ChatRead = 1,
	ChatSend = 2,
	ChatReply = 4,   // answer one comment (else the reply is sent as "@name ...")
	ChatDelete = 8,
	ChatBan = 16,
	ChatTimeout = 32 // ban for a while
};

enum class LinkMethod {
	Login,     // "sign in with ..." (OAuth), the app gets the ingest URL itself
	StreamKey, // the user pastes a server + stream key once
};

// One streaming destination (YouTube, Facebook, TikTok, ...).
class Platform : public QObject {
	Q_OBJECT

public:
	using QObject::QObject;

	virtual QString id() const = 0;
	virtual QString name() const = 0;
	virtual QString badge() const = 0; // short label for the coloured square
	virtual QColor color() const = 0;
	virtual LinkMethod method() const = 0;

	// OAuth keys compiled into this build? (Login platforms only.)
	virtual bool configured() const { return true; }
	virtual bool isLinked() const = 0;
	virtual QString accountName() const { return {}; }

	// Starts linking. Login platforms open the browser; key platforms ask for
	// server + key. Ends with linkChanged() or linkFailed().
	virtual void link(QWidget *parent) = 0;
	virtual void unlink() = 0;
	// The user says they approved the sign-in in the browser: check now (device-code platforms).
	virtual void checkLink() {}

	// Asks for an ingest endpoint for a new broadcast. Ends with prepared() or
	// prepareFailed(). Called right before the stream starts.
	virtual void prepareStream(const StreamInfo &info) = 0;
	// Called after the stream stopped (end the broadcast if the API needs it).
	virtual void finishStream() {}
	// How long prepareStream() may take before the stream gives up on this platform.
	virtual int prepareTimeoutMs() const { return 45000; }

	virtual Canvas defaultCanvas() const { return Canvas::Wide; }
	// Highest video bitrate (kbps) the platform takes reliably; 0 = no limit.
	// Platforms sharing a canvas share one encoder, so the lowest limit wins.
	virtual int maxVideoKbps() const { return 0; }

	// Live chat of the broadcast the app started: comments come in with
	// chatMessage() while the stream runs (started on prepared, stopped in
	// finishStream()). Results and errors of the actions come back as chatNotice().
	virtual int chatCaps() const { return 0; }
	// Why the chat cannot be read here (shown in the comments panel), if so.
	virtual QString chatLimit() const { return QStringLiteral("التعليقات من هالمنصة ما بتوصل للبرنامج."); }
	bool chatActive() const { return m_chatActive; }
	virtual void sendChat(const QString &text, const ChatMessage &replyTo) {}
	virtual void deleteChat(const ChatMessage &m) {}
	// seconds = 0: for good
	virtual void banChat(const ChatMessage &m, int seconds) {}

	// The API address; LS_API_MOCK=http://127.0.0.1:port points every platform
	// at a local test server instead (used by the automated tests).
	static QString apiBase(const QString &real, const QString &mockPrefix);

	// Per-destination choices, stored in Settings.
	bool enabled() const;
	void setEnabled(bool on);
	Canvas canvas() const;
	void setCanvas(Canvas c);

signals:
	void linkChanged();
	void linkFailed(const QString &message);
	// Shown while linking, e.g. a device code the user must type.
	void linkProgress(const QString &message);
	// Device sign-in (Facebook, Twitch): the code to type on the page at url.
	void linkCode(const QString &code, const QString &url);
	void prepared(const StreamEndpoint &endpoint);
	void prepareFailed(const QString &message);

	void chatMessage(const ChatMessage &m);
	// A message (id) or everything one user wrote (authorId) was taken down.
	void chatRemoved(const QString &id, const QString &authorId);
	void chatStateChanged();
	void chatNotice(const QString &text, bool error);

protected:
	// Token helpers for OAuth platforms.
	TokenSet loadTokens() const;
	void saveTokens(const TokenSet &t);
	void clearTokens();
	QString setting(const QString &name, const QString &def = {}) const;
	void setSetting(const QString &name, const QString &value);
	void setChatActive(bool on);

private:
	bool m_chatActive = false;
};
