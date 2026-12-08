#pragma once

#include <QSettings>
#include <QString>
#include <QVariant>

// Persistent application settings (stored as an .ini file in the user's
// app-data folder). Keys use "section/name".
class Settings {
public:
	static Settings &get();

	QVariant value(const QString &key, const QVariant &def = {}) const;
	void setValue(const QString &key, const QVariant &v);

	bool flag(const QString &key, bool def = false) const { return value(key, def).toBool(); }
	int integer(const QString &key, int def = 0) const { return value(key, def).toInt(); }
	QString text(const QString &key, const QString &def = {}) const { return value(key, def).toString(); }

	// Folder for config, scene collection and logs.
	static QString configDir();
	static QString defaultRecordingDir();

	void sync();

private:
	Settings();
	QSettings *m_s;
};
