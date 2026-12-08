#pragma once

#include <obs.hpp>
#include <QString>

// Small helpers between libobs (UTF-8 C strings) and Qt.
inline QString QT_UTF8(const char *s)
{
	return QString::fromUtf8(s ? s : "");
}

inline QByteArray QT_TO_UTF8(const QString &s)
{
	return s.toUtf8();
}

// libobs handles travel through Qt signals and QVariant.
#include <QMetaType>
Q_DECLARE_OPAQUE_POINTER(obs_source_t *)
Q_DECLARE_METATYPE(obs_source_t *)
Q_DECLARE_OPAQUE_POINTER(obs_sceneitem_t *)
Q_DECLARE_METATYPE(obs_sceneitem_t *)
