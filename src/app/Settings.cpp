#include "Settings.h"

#include <QDir>
#include <QStandardPaths>

Settings &Settings::get()
{
	static Settings s;
	return s;
}

Settings::Settings()
{
	QDir().mkpath(configDir());
	m_s = new QSettings(configDir() + "/live.studio.ini", QSettings::IniFormat);
}

QString Settings::configDir()
{
	return QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
}

QString Settings::defaultRecordingDir()
{
	QString dir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
	if (dir.isEmpty())
		dir = QDir::homePath();
	return dir + "/live.studio";
}

QVariant Settings::value(const QString &key, const QVariant &def) const
{
	return m_s->value(key, def);
}

void Settings::setValue(const QString &key, const QVariant &v)
{
	m_s->setValue(key, v);
}

void Settings::sync()
{
	m_s->sync();
}
