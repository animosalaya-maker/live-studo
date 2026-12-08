#pragma once

#include <QString>

// Keeps secrets (OAuth tokens, stream keys) out of the plain settings file.
// Windows: Windows Credential Manager (encrypted per user).
// Other systems: the settings file (development builds only).
namespace TokenStore {
bool write(const QString &key, const QString &secret);
QString read(const QString &key);
void remove(const QString &key);
} // namespace TokenStore
