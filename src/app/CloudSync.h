#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <functional>

class Platform;

// Keeps the streamer's scenes, backgrounds and Livey links on the Livey server
// (livey.live), per streaming account: whoever signs in with the same YouTube /
// Twitch / Facebook account on another PC gets them back.
//
// - After every save of the scene collection the changes are uploaded (files
//   once each, by SHA-256).
// - When an account is linked, or at start-up when the server has a newer copy
//   (saved on another PC), the saved copy is downloaded and the app restarts
//   with it. The local copy before that is kept as scenes.before-cloud.json.
class CloudSync : public QObject {
	Q_OBJECT
public:
	static CloudSync &get();

	// The account the data belongs to: the first linked of YouTube, Twitch, Facebook.
	Platform *account() const;
	QString accountKey() const; // e.g. "youtube:My Channel"; empty when none

	// Called once the main window is up: checks the server for this account.
	void start();
	// Upload now (also called a few seconds after each collection save).
	void pushNow();

	// A downloaded collection waiting for the restart is put in place here,
	// before ObsCore loads scenes.json. Call before loading the collection.
	static void applyPendingCollection();

signals:
	void message(const QString &text, bool error);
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
	void withToken(std::function<void(Platform *, const QString &)> ok);
	QJsonObject buildProfile(QStringList &files, QByteArray *hash) const;
	void uploadFiles(Platform *p, const QString &token, QStringList files, std::function<void(bool)> done);
	void downloadFiles(Platform *p, const QString &token, QStringList shas, const QJsonObject &profile, std::function<void(bool)> done);

	bool m_busy = false;
	bool m_checked = false;    // the server answered for this account: uploads may start
	bool m_restarting = false; // a downloaded copy waits for the restart: no more uploads
	bool m_pushAgain = false;
	class QTimer *m_pushTimer;
	QString m_lastAccount;
};
