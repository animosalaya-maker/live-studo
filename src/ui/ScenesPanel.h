#pragma once

#include <QFrame>

class QListWidget;

// Left-most panel: the list of scenes (add, remove, rename, reorder).
class ScenesPanel : public QFrame {
	Q_OBJECT

public:
	explicit ScenesPanel(QWidget *parent = nullptr);

private:
	void reload();
	void addScene();
	void removeScene();
	void renameScene();

	QListWidget *m_list;
};
