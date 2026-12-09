#include "TokenStore.h"

#include "app/Settings.h"

#ifdef _WIN32
#include <windows.h>
#include <wincred.h>

static std::wstring target(const QString &key)
{
	return (QStringLiteral("live.studio/") + key).toStdWString();
}

// Credential Manager keeps at most 2560 bytes per entry (CRED_MAX_CREDENTIAL_BLOB_SIZE):
// longer secrets (e.g. many Facebook Page tokens) go in numbered parts, and the
// entry itself then only says how many: "\x01parts:<n>".
static const int kPart = 2048;
static const QByteArray kPartsTag = QByteArrayLiteral("\x01parts:");

static bool writeOne(const QString &name, const QByteArray &blob)
{
	const std::wstring t = target(name);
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

static bool readOne(const QString &name, QByteArray &out)
{
	PCREDENTIALW cred = nullptr;
	if (!CredReadW(target(name).c_str(), CRED_TYPE_GENERIC, 0, &cred))
		return false;
	out = QByteArray(reinterpret_cast<const char *>(cred->CredentialBlob), int(cred->CredentialBlobSize));
	CredFree(cred);
	return true;
}

static void removeParts(const QString &key, int from)
{
	for (int i = from; i < 1000; i++)
		if (!CredDeleteW(target(key + "#" + QString::number(i)).c_str(), CRED_TYPE_GENERIC, 0))
			break;
}

bool TokenStore::write(const QString &key, const QString &secret)
{
	const QByteArray blob = secret.toUtf8();
	if (blob.size() <= kPart) {
		removeParts(key, 1);
		return writeOne(key, blob);
	}
	const int n = int((blob.size() + kPart - 1) / kPart);
	for (int i = 0; i < n; i++)
		if (!writeOne(key + "#" + QString::number(i + 1), blob.mid(i * kPart, kPart)))
			return false;
	removeParts(key, n + 1);
	return writeOne(key, kPartsTag + QByteArray::number(n));
}

QString TokenStore::read(const QString &key)
{
	QByteArray blob;
	if (!readOne(key, blob))
		return {};
	if (blob.startsWith(kPartsTag)) {
		const int n = blob.mid(kPartsTag.size()).toInt();
		QByteArray all, part;
		for (int i = 1; i <= n; i++) {
			if (!readOne(key + "#" + QString::number(i), part))
				return {};
			all += part;
		}
		blob = all;
	}
	return QString::fromUtf8(blob);
}

void TokenStore::remove(const QString &key)
{
	CredDeleteW(target(key).c_str(), CRED_TYPE_GENERIC, 0);
	removeParts(key, 1);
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
