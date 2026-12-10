#pragma once

#include "KeyPlatform.h"

#include <QPointer>
#include <QStringList>

class QCefWidget;
class QTimer;
class QWidget;

// TikTok: streams with a server + stream key like the other key platforms.
// TikTok offers apps no way to read LIVE comments, so the comments are read
// the way a viewer sees them: the built-in browser opens the user's public
// live page (tiktok.com/@name/live) out of sight and picks the comments off
// the page. Read only; when TikTok changes its page the panel says that
// TikTok comments are not coming in right now, and the stream goes on.
class TikTok : public KeyPlatform {
	Q_OBJECT

public:
	explicit TikTok(QObject *parent = nullptr);

	// Linking opens TikTok's LIVE Producer page in the app: the user logs in
	// once, the app reads the server and stream key off the page. Before every
	// stream the page is opened again and the new key read (TikTok changes it).
	// Typing the server and key by hand still works.
	void link(QWidget *parent) override;
	bool isLinked() const override;
	QString accountName() const override;
	void unlink() override;
	int prepareTimeoutMs() const override;
	void prepareStream(const StreamInfo &info) override;
	void finishStream() override;

	int chatCaps() const override;
	QString chatLimit() const override;

	// the @name whose live page is read
	QString username() const;
	void setUsername(const QString &name);
	// Puts the hidden live page on screen, e.g. to answer a TikTok check or log in.
	void showChatPage();

private slots:
	void onTitle(const QString &title);
	void onProducerTitle(const QString &title);

private:
	void startChat();
	void stopChat();
	void reload();
	void problem();
	QString keyAccountName() const;
	bool producerMode() const { return setting("producer") == QStringLiteral("1"); }
	void openProducer(bool forStream, QWidget *parent);
	void closeProducer();
	void askUsername(QWidget *parent);
	// "Sign in with TikTok" (Login Kit): the user signs in on TikTok's own
	// page in the browser; the app gets the account's name and picture
	// (user.info.basic), not a stream key. The key still comes from the
	// Producer page or is typed in.
	bool loginConfigured() const;
	bool signedIn() const;
	void signIn(QWidget *parent);
	void chooseKeyWay(QWidget *parent, const QString &intro);

	QPointer<QWidget> m_prodHost;
	QCefWidget *m_prodWeb = nullptr;
	class QLabel *m_prodHint = nullptr;
	bool m_prodForStream = false; // waiting for a key to start a stream with
	bool m_prodGotKey = false;
	QTimer *m_prodTimeout = nullptr;

	QWidget *m_host = nullptr;
	QCefWidget *m_web = nullptr;
	QTimer *m_watch = nullptr;
	qint64 m_lastBeat = 0;  // last sign of life from the page (ms)
	qint64 m_startedAt = 0; // when the page was opened
	bool m_found = false;   // the page shows a chat
	bool m_toldProblem = false;
	bool m_wanted = false;     // a stream is on: keep the page open
	qint64 m_lastReload = 0;
	qint64 m_lastChatSeen = 0; // when the page last showed a chat
	QStringList m_recent;      // author + text of the last comments...
	qint64 m_skipRepeatsUntil = 0; // ...skipped only right after a reload, when the page shows them again
	int m_nextId = 1;
};
