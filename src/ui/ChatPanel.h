#pragma once

#include "platforms/Platform.h"

#include <QFrame>
#include <QList>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTextBrowser;
class QToolButton;

// «التعليقات»: the comments of the stream the app started, from every
// platform that lets an app read them, in one list. From each comment the
// streamer can reply, delete it, mute the writer for 5 minutes or ban them.
class ChatPanel : public QFrame {
	Q_OBJECT

public:
	explicit ChatPanel(QWidget *parent = nullptr);

	// Back into the main window if it was popped out into its own window.
	void dockBack();

signals:
	void docked();
	void poppedOut();
	// comments that came in while the panel was not on screen
	void unreadChanged(int count);

protected:
	void closeEvent(QCloseEvent *e) override;
	void showEvent(QShowEvent *e) override;

private:
	struct Entry {
		int key;
		ChatMessage m;
		bool removed = false;
		bool notice = false;
		bool error = false;
	};

	void add(const ChatMessage &m);
	void addNotice(const QString &text, bool error);
	void markRemoved(const QString &id, const QString &authorId);
	void onLink(const QUrl &url);
	void send();
	void setReply(const Entry *e);
	void popOut();
	void refreshTargets();
	void refreshState();
	void rerender();
	QString html(const Entry &e) const;
	void appendHtml(const QString &h);
	Entry *find(int key);

	QTextBrowser *m_view;
	QLabel *m_state;
	QLabel *m_empty;
	QWidget *m_replyBar;
	QLabel *m_replyLabel;
	QComboBox *m_target;
	QLineEdit *m_input;
	QPushButton *m_send;
	QToolButton *m_pop;
	QLabel *m_title;
	int m_unread = 0;
	QString m_chosenTarget; // "" = every platform
	QList<Entry> m_entries;
	int m_nextKey = 1;
	int m_replyKey = 0;
	QWidget *m_home = nullptr; // where it sits in the main window
	int m_homeIndex = -1;
};
