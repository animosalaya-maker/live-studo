#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

// Keeps the streamer's scenes, backgrounds and Livey links on their Livey
// account (livey.live): whoever signs in with the same Livey account on another
// PC gets them back, and sees them on the site under «مشاهدي». Any streaming
// platform (or none) works: the Livey account is the identity.
//
// - Sign-in goes through the browser: the app shows sha256(v) to the site, the
//   user approves it while logged in to Livey, the app trades v for its token.
// - After every save of the scene collection the changes are uploaded (files
//   once each, by SHA-256).
// - On sign-in, or at start-up when the server has a newer copy (saved on
//   another PC), the saved copy is downloaded and the app restarts with it.
//   The local copy before that is kept as scenes.before-cloud.json.
class CloudSync : public QObject {
	Q_OBJECT
public:
	static CloudSync &get();

	bool signedIn() const;
	QString accountName() const; // the Livey account's name or e-mail
	QString accountKey() const;  // "livey:<id>"; empty when signed out

	// Opens the browser to approve this app on the Livey account.
	void signIn();
	void signOut();
	bool signingIn() const { return m_signingIn; }

	// One-time code that logs the app's own browser window (Livey inside the
	// app) in to the same account: open server()/api/studio/web?code=…&next=…
	void webCode(std::function<void(const QString &code)> done);
	static QString server();

	// Called once the main window is up: checks the server for this account.
	void start();
	// Upload now (also called a few seconds after each collection save).
	void pushNow();

	// A downloaded collection waiting for the restart is put in place here,
	// before ObsCore loads scenes.json. Call before loading the collection.
	static void applyPendingCollection();

signals:
	void message(const QString &text, bool error);
	void accountChanged();
	// The server has a newer copy than this PC (saved on another PC).
	void newerOnServer(qint64 serverTime);
	// A downloaded copy is ready; the app has to restart to load it.
	void restartNeeded(const QString &why);

public slots:
	// Downloads the saved copy and prepares it for the restart.
	void pull(const QString &why);

private:
	CloudSync();
	void check(bool accountChanged);
	void schedulePush();
	void pollLink(const QByteArray &v, int triesLeft);
	bool lostLogin(int status); // 401: the token is no good any more → signed out
	QJsonObject buildProfile(QStringList &files, QByteArray *hash) const;
	void uploadFiles(QStringList files, std::function<void(bool)> done);
	void downloadFiles(QStringList shas, const QJsonObject &profile, std::function<void(bool)> done);

	bool m_busy = false;
	bool m_checked = false;    // the server answered for this account: uploads may start
	bool m_restarting = false; // a downloaded copy waits for the restart: no more uploads
	bool m_pushAgain = false;
	bool m_signingIn = false;
	QString m_linkUrl;
	class QTimer *m_pushTimer;
};
