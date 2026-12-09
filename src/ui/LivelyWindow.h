#pragma once

#include <QDialog>
#include <QString>

class QCefWidget;
struct QCef;
class QLabel;

// The Livey site (livey.live: scenes / packages, alerts) opened inside live.studio, so the
// user never leaves the app. Logins are kept between runs. "Add to the stream"
// puts the page that is open (an overlay or alert link) into the current scene
// as a browser source.
class LivelyWindow : public QDialog {
	Q_OBJECT
public:
	enum Section { Scenes, Packages };
	// Opens (or brings to front) the window on that section of the site.
	static void open(Section section, QWidget *parent);
	// Opens a page of the Livey site, e.g. "/scenes".
	static void openPath(const QString &path, QWidget *parent);
	// The Livey scene editor inside the app; with addToStream the scene is also put
	// in the current scene, once the page knows the account.
	static void openEditor(QWidget *parent, bool addToStream);

	static QString url(Section section);
	// The built-in browser (obs-browser), started on first use; nullptr when the
	// build has none (e.g. Linux).
	static QCef *browser();
	static void setUrl(Section section, const QString &url);

private slots:
	void onUrlChanged(const QString &url);
	void onTitle(const QString &title);

private:
	explicit LivelyWindow(QWidget *parent);
	void show(Section section);
	// Loads a page; on the Livey site, logged in with the app's Livey account first.
	void load(const QString &url);
	void addCurrentPageToStream();
	void addPage(const QString &page, int width, int height);

	QCefWidget *m_web = nullptr;
	QLabel *m_title;
	QString m_currentUrl;
	QString m_afterLogin; // the Livey page to go back to once the app has signed in
};
