#pragma once

#include "obs/ObsRefs.h"

#include <QDialog>
#include <QList>

class QLineEdit;
class QListWidget;
class QRadioButton;

struct SourceType {
	QString id;
	QString name;
	QString icon; // emoji-free short glyph for menus
};

// Names and order of source types in the "＋" menu.
namespace SourceTypes {
QList<SourceType> list();          // video/mixed inputs, most used first
QList<SourceType> audioList();     // audio-only inputs (mixer "＋")
QString displayName(const char *id);
} // namespace SourceTypes

// "Create new or add existing" step after the user picks a type, like OBS.
class AddSourceDialog : public QDialog {
	Q_OBJECT

public:
	AddSourceDialog(const QString &typeId, QWidget *parent = nullptr);

	// Runs the whole flow: dialog, create/add, then the properties window.
	// Returns the added source or nullptr.
	static obs_source_t *run(const QString &typeId, QWidget *parent, bool globalAudio = false);

	bool createNew() const;
	QString newName() const;
	QString existingName() const;
	bool visible() const;

private:
	QString m_typeId;
	QRadioButton *m_new;
	QRadioButton *m_existing;
	QLineEdit *m_name;
	QListWidget *m_list;
	class QCheckBox *m_visible;
};
