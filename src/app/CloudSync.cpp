#include "CloudSync.h"

#include "Settings.h"
#include "auth/OAuth.h"
#include "obs/ObsCore.h"
#include "platforms/PlatformRegistry.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QTimer>
#include <memory>

static const qint64 kFileMax = 150LL * 1024 * 1024; // same limit as the server
static const char *kCloudPrefix = "cloud:";           // "cloud:<sha256>/<file name>" in the saved copy
// settings that travel with the account (the Livey links among them)
static const QStringList kSyncedSettings = {"lively/scenes_url", "lively/packages_url", "video/canvas_mode",
					    "transition/id", "transition/duration"};

static QString server()
{
	return Settings::get().text("cloud/server", QStringLiteral("https://livey.live"));
}
static QString collectionFile()
{
	return Settings::configDir() + "/scenes.json";
}
static QString pendingFile()
{
	return Settings::configDir() + "/scenes.cloud.json";
}
static QString cacheDir()
{
	return Settings::configDir() + "/cloud-files";
}

CloudSync &CloudSync::get()
{
	static CloudSync s;
	return s;
}

CloudSync::CloudSync()
{
	m_pushTimer = new QTimer(this);
	m_pushTimer->setSingleShot(true);
	m_pushTimer->setInterval(5000);
	connect(m_pushTimer, &QTimer::timeout, this, &CloudSync::pushNow);
}

Platform *CloudSync::account() const
{
	for (const char *id : {"youtube", "twitch", "facebook"}) {
		Platform *p = PlatformRegistry::get().byId(id);
		if (p && p->isLinked())
			return p;
	}
	return nullptr;
}

QString CloudSync::accountKey() const
{
	Platform *p = account();
	return p ? p->id() + ":" + p->accountName() : QString();
}

void CloudSync::applyPendingCollection()
{
	if (!QFile::exists(pendingFile()))
		return;
	const QString before = Settings::configDir() + "/scenes.before-cloud.json";
	QFile::remove(before);
	if (QFile::exists(collectionFile()))
		QFile::copy(collectionFile(), before);
	QFile::remove(collectionFile());
	QFile::rename(pendingFile(), collectionFile());
}

void CloudSync::start()
{
	connect(&ObsCore::get(), &ObsCore::collectionSaved, this, &CloudSync::schedulePush);
	for (Platform *p : PlatformRegistry::get().all())
		connect(p, &Platform::linkChanged, this, [this]() {
			const QString key = accountKey();
			if (key != m_lastAccount) {
				m_lastAccount = key;
				if (!key.isEmpty())
					check(true);
			}
		});
	m_lastAccount = accountKey();
	if (!m_lastAccount.isEmpty())
		check(Settings::get().text("cloud/account") != m_lastAccount);
}

void CloudSync::withToken(std::function<void(Platform *, const QString &)> ok)
{
	Platform *p = account();
	if (!p)
		return;
	p->cloudToken([p, ok](const QString &t) { ok(p, t); },
		      [this](const QString &e) { emit message(QStringLiteral("حفظ المشاهد على حسابك: ") + e, false); });
}

static QNetworkRequest request(Platform *p, const QString &token, const QString &path)
{
	QNetworkRequest r(QUrl(server() + path));
	r.setRawHeader("Authorization", "Bearer " + token.toUtf8());
	r.setRawHeader("X-Studio-Platform", p->id().toUtf8());
	r.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
	return r;
}

static int status(QNetworkReply *r)
{
	return r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
}

// Asks the server what it has for this account. accountChanged: someone just
// signed in with an account this PC has not synced with: take the server's copy.
void CloudSync::check(bool accountChanged)
{
	m_checked = false;
	withToken([this, accountChanged](Platform *p, const QString &token) {
		QNetworkReply *r = Net::manager()->get(request(p, token, "/api/studio/profile"));
		connect(r, &QNetworkReply::finished, this, [this, r, accountChanged]() {
			r->deleteLater();
			const int code = status(r);
			// the server's own "nothing saved" is JSON; an HTML 404 means it has no cloud save yet
			const bool fromStudio = r->header(QNetworkRequest::ContentTypeHeader).toString().contains("json");
			if (code == 404 && !fromStudio) {
				emit message(QStringLiteral("حفظ المشاهد على الحساب لسا مش مفعّل على livey.live"), false);
				return;
			}
			if (code == 404) { // nothing saved yet: this PC's scenes become the account's
				m_checked = true;
				Settings::get().setValue("cloud/account", accountKey());
				ObsCore::get().saveCollection(); // a fresh install has no scenes.json yet
				pushNow();
				return;
			}
			if (code != 200) {
				emit message(QStringLiteral("ما قدرنا نوصل لحفظ المشاهد على livey.live (%1)").arg(code ? QString::number(code) : r->errorString()),
					     false);
				return; // pushes stay off until the server answers, so nothing newer gets overwritten
			}
			const qint64 serverTime = r->rawHeader("X-Studio-Updated").toLongLong();
			const qint64 mine = Settings::get().value("cloud/updated", 0).toLongLong();
			m_checked = true;
			if (accountChanged)
				pull(QStringLiteral("رجّعنالك المشاهد والخلفيات المحفوظة بحسابك."));
			else if (serverTime > mine + 1000)
				emit newerOnServer(serverTime);
			else
				schedulePush();
		});
	});
}

void CloudSync::schedulePush()
{
	if (m_checked && !m_restarting && account())
		m_pushTimer->start();
}

static QString sha256Of(const QString &path)
{
	// files rarely change: remember the hash per path + size + time
	static QHash<QString, QPair<QString, QString>> cache;
	const QFileInfo fi(path);
	const QString stamp = QString::number(fi.size()) + "|" + QString::number(fi.lastModified().toMSecsSinceEpoch());
	auto it = cache.find(path);
	if (it != cache.end() && it->first == stamp)
		return it->second;
	QFile f(path);
	if (!f.open(QIODevice::ReadOnly))
		return {};
	QCryptographicHash h(QCryptographicHash::Sha256);
	h.addData(&f);
	const QString sha = QString::fromLatin1(h.result().toHex());
	cache.insert(path, {stamp, sha});
	return sha;
}

// Replaces every local file the scenes use (pictures, videos, ...) with
// "cloud:<sha>/<name>" and lists those files (path + sha).
static QJsonValue swapFilesOut(const QJsonValue &v, QJsonObject &files, QStringList &paths)
{
	if (v.isObject()) {
		QJsonObject o = v.toObject();
		for (auto it = o.begin(); it != o.end(); ++it)
			it.value() = swapFilesOut(it.value(), files, paths);
		return o;
	}
	if (v.isArray()) {
		QJsonArray a = v.toArray();
		for (int i = 0; i < a.size(); i++)
			a[i] = swapFilesOut(a[i], files, paths);
		return a;
	}
	if (!v.isString())
		return v;
	const QString s = v.toString();
	if (s.size() < 4 || !QDir::isAbsolutePath(s))
		return v;
	const QFileInfo fi(s);
	if (!fi.isFile() || fi.size() <= 0 || fi.size() > kFileMax)
		return v;
	const QString sha = sha256Of(s);
	if (sha.isEmpty())
		return v;
	if (!files.contains(sha)) {
		files.insert(sha, QJsonObject{{"name", fi.fileName()}, {"size", fi.size()}});
		paths << sha + "\n" + s;
	}
	return QString(kCloudPrefix) + sha + "/" + fi.fileName();
}

static QJsonValue swapFilesIn(const QJsonValue &v)
{
	if (v.isObject()) {
		QJsonObject o = v.toObject();
		for (auto it = o.begin(); it != o.end(); ++it)
			it.value() = swapFilesIn(it.value());
		return o;
	}
	if (v.isArray()) {
		QJsonArray a = v.toArray();
		for (int i = 0; i < a.size(); i++)
			a[i] = swapFilesIn(a[i]);
		return a;
	}
	const QString s = v.toString();
	if (!v.isString() || !s.startsWith(kCloudPrefix))
		return v;
	const QString rest = s.mid(int(strlen(kCloudPrefix)));
	const int slash = rest.indexOf('/');
	if (slash != 64)
		return v;
	return cacheDir() + "/" + rest.left(64) + "/" + QFileInfo(rest.mid(65)).fileName();
}

QJsonObject CloudSync::buildProfile(QStringList &files, QByteArray *hash) const
{
	QFile f(collectionFile());
	if (!f.open(QIODevice::ReadOnly))
		return {};
	const QJsonObject collection = QJsonDocument::fromJson(f.readAll()).object();
	if (collection.isEmpty())
		return {};
	QJsonObject fileList;
	QJsonObject settings;
	for (const QString &k : kSyncedSettings) {
		const QVariant val = Settings::get().value(k);
		if (val.isValid())
			settings.insert(k, QJsonValue::fromVariant(val));
	}
	QJsonObject profile{{"v", 1},
			    {"app", "live.studio"},
			    {"collection", swapFilesOut(collection, fileList, files)},
			    {"settings", settings}};
	profile.insert("files", fileList);
	if (hash)
		*hash = QCryptographicHash::hash(QJsonDocument(profile).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex();
	return profile;
}

void CloudSync::pushNow()
{
	if (!m_checked || m_restarting || !account())
		return;
	if (m_busy) {
		m_pushAgain = true;
		return;
	}
	QStringList files;
	QByteArray hash;
	const QJsonObject profile = buildProfile(files, &hash);
	if (profile.isEmpty() || hash == Settings::get().value("cloud/hash").toByteArray())
		return;
	m_busy = true;
	withToken([this, profile, files, hash](Platform *p, const QString &token) {
		uploadFiles(p, token, files, [this, p, token, profile, hash](bool ok) {
			if (!ok) {
				m_busy = false;
				return;
			}
			QNetworkRequest req = request(p, token, "/api/studio/profile");
			req.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
			QNetworkReply *r = Net::manager()->put(req, QJsonDocument(profile).toJson(QJsonDocument::Compact));
			connect(r, &QNetworkReply::finished, this, [this, r, hash]() {
				r->deleteLater();
				m_busy = false;
				const QJsonObject body = QJsonDocument::fromJson(r->readAll()).object();
				if (status(r) != 200) {
					emit message(QStringLiteral("ما انحفظت المشاهد على حسابك: ") +
							     body.value("error").toString(r->errorString()),
						     false);
					return;
				}
				Settings &s = Settings::get();
				s.setValue("cloud/hash", hash);
				s.setValue("cloud/updated", qint64(body.value("updated").toDouble()));
				s.setValue("cloud/account", accountKey());
				emit message(QStringLiteral("انحفظت مشاهدك على حسابك ✓"), false);
				if (m_pushAgain) {
					m_pushAgain = false;
					schedulePush();
				}
			});
		});
	});
	// the token callback may never come (no account any more): don't stay busy
	QTimer::singleShot(120000, this, [this]() { m_busy = false; });
}

// Uploads the files the server doesn't have yet, one after another.
void CloudSync::uploadFiles(Platform *p, const QString &token, QStringList files, std::function<void(bool)> done)
{
	if (files.isEmpty()) {
		done(true);
		return;
	}
	const QString entry = files.takeFirst();
	const QString sha = entry.section('\n', 0, 0), path = entry.section('\n', 1);
	const QString path_ = "/api/studio/file/" + sha;
	QNetworkReply *head = Net::manager()->head(request(p, token, path_));
	connect(head, &QNetworkReply::finished, this, [=]() {
		head->deleteLater();
		if (status(head) == 200) { // already there
			uploadFiles(p, token, files, done);
			return;
		}
		auto *f = new QFile(path);
		if (!f->open(QIODevice::ReadOnly)) {
			delete f;
			uploadFiles(p, token, files, done); // gone meanwhile: skip it
			return;
		}
		emit message(QStringLiteral("عم نرفع «%1» لحسابك…").arg(QFileInfo(path).fileName()), false);
		QNetworkRequest req = request(p, token, path_);
		req.setHeader(QNetworkRequest::ContentTypeHeader, "application/octet-stream");
		req.setHeader(QNetworkRequest::ContentLengthHeader, f->size());
		QNetworkReply *r = Net::manager()->put(req, f);
		f->setParent(r);
		connect(r, &QNetworkReply::finished, this, [=]() {
			r->deleteLater();
			if (status(r) != 200) {
				const QJsonObject body = QJsonDocument::fromJson(r->readAll()).object();
				emit message(QStringLiteral("ما انرفع «%1»: %2")
						     .arg(QFileInfo(path).fileName(), body.value("error").toString(r->errorString())),
					     false);
				if (status(r) == 413) { // too big for the server: carry on without it
					uploadFiles(p, token, files, done);
					return;
				}
				done(false);
				return;
			}
			uploadFiles(p, token, files, done);
		});
	});
}

void CloudSync::pull(const QString &why)
{
	if (m_restarting)
		return;
	withToken([this, why](Platform *p, const QString &token) {
		QNetworkReply *r = Net::manager()->get(request(p, token, "/api/studio/profile"));
		connect(r, &QNetworkReply::finished, this, [this, r, p, token, why]() {
			r->deleteLater();
			if (status(r) != 200) {
				emit message(QStringLiteral("ما قدرنا نجيب مشاهدك المحفوظة (%1)").arg(status(r)), true);
				return;
			}
			const qint64 serverTime = r->rawHeader("X-Studio-Updated").toLongLong();
			const QJsonObject profile = QJsonDocument::fromJson(r->readAll()).object();
			if (profile.value("collection").toObject().isEmpty()) {
				emit message(QStringLiteral("النسخة المحفوظة على حسابك فاضية أو تالفة"), true);
				return;
			}
			const QStringList shas = profile.value("files").toObject().keys();
			downloadFiles(p, token, shas, profile, [this, profile, serverTime, why](bool ok) {
				if (!ok) {
					emit message(QStringLiteral("ما قدرنا ننزّل كل الخلفيات، جرّب بعد شوي"), true);
					return;
				}
				const QJsonValue collection = swapFilesIn(profile.value("collection"));
				QSaveFile out(pendingFile());
				if (!out.open(QIODevice::WriteOnly) || out.write(QJsonDocument(collection.toObject()).toJson()) < 0 ||
				    !out.commit()) {
					emit message(QStringLiteral("ما قدرنا نحفظ المشاهد على الكمبيوتر"), true);
					return;
				}
				Settings &s = Settings::get();
				const QJsonObject settings = profile.value("settings").toObject();
				for (const QString &k : kSyncedSettings)
					if (settings.contains(k))
						s.setValue(k, settings.value(k).toVariant());
				s.setValue("cloud/updated", serverTime);
				s.setValue("cloud/account", accountKey());
				s.setValue("cloud/hash", QByteArray());
				s.sync();
				m_restarting = true; // never upload the old scenes over the ones just downloaded
				emit restartNeeded(why);
			});
		});
	});
}

void CloudSync::downloadFiles(Platform *p, const QString &token, QStringList shas, const QJsonObject &profile,
			      std::function<void(bool)> done)
{
	if (shas.isEmpty()) {
		done(true);
		return;
	}
	const QString sha = shas.takeFirst();
	const QString name = QFileInfo(profile.value("files").toObject().value(sha).toObject().value("name").toString()).fileName();
	const QString dir = cacheDir() + "/" + sha;
	const QString target = dir + "/" + (name.isEmpty() ? sha : name);
	if (sha.size() != 64 || QFileInfo(target).isFile()) {
		downloadFiles(p, token, shas, profile, done);
		return;
	}
	QDir().mkpath(dir);
	auto out = std::make_shared<QSaveFile>(target);
	if (!out->open(QIODevice::WriteOnly)) {
		done(false);
		return;
	}
	emit message(QStringLiteral("عم ننزّل «%1» من حسابك…").arg(name), false);
	QNetworkReply *r = Net::manager()->get(request(p, token, "/api/studio/file/" + sha));
	connect(r, &QNetworkReply::readyRead, this, [r, out]() { out->write(r->readAll()); });
	connect(r, &QNetworkReply::finished, this, [=]() {
		r->deleteLater();
		out->write(r->readAll());
		if (status(r) != 200 || !out->commit()) {
			out->cancelWriting();
			done(false);
			return;
		}
		downloadFiles(p, token, shas, profile, done);
	});
}
