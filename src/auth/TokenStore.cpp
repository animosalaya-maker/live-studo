#include "TokenStore.h"

#include "app/Settings.h"

#ifdef _WIN32
#include <windows.h>
#include <wincred.h>

static std::wstring target(const QString &key)
{
	return (QStringLiteral("live.studio/") + key).toStdWString();
}

bool TokenStore::write(const QString &key, const QString &secret)
{
	const QByteArray blob = secret.toUtf8();
	const std::wstring t = target(key);
	CREDENTIALW cred{};
	cred.Type = CRED_TYPE_GENERIC;
	cred.TargetName = const_cast<LPWSTR>(t.c_str());
	cred.CredentialBlobSize = DWORD(blob.size());
	cred.CredentialBlob = reinterpret_cast<LPBYTE>(const_cast<char *>(blob.constData()));
	cred.Persist = CRED_PERSIST_LOCAL_MACHINE;
	static const wchar_t user[] = L"live.studio";
	cred.UserName = const_cast<LPWSTR>(user);
	return CredWriteW(&cred, 0) == TRUE;
}

QString TokenStore::read(const QString &key)
{
	PCREDENTIALW cred = nullptr;
	if (!CredReadW(target(key).c_str(), CRED_TYPE_GENERIC, 0, &cred))
		return {};
	const QString out = QString::fromUtf8(reinterpret_cast<const char *>(cred->CredentialBlob),
					      int(cred->CredentialBlobSize));
	CredFree(cred);
	return out;
}

void TokenStore::remove(const QString &key)
{
	CredDeleteW(target(key).c_str(), CRED_TYPE_GENERIC, 0);
}

#else

bool TokenStore::write(const QString &key, const QString &secret)
{
	Settings::get().setValue("secrets/" + key, QString::fromLatin1(secret.toUtf8().toBase64()));
	Settings::get().sync();
	return true;
}

QString TokenStore::read(const QString &key)
{
	return QString::fromUtf8(QByteArray::fromBase64(Settings::get().text("secrets/" + key).toLatin1()));
}

void TokenStore::remove(const QString &key)
{
	Settings::get().setValue("secrets/" + key, QString());
}

#endif
