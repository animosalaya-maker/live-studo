#pragma once

#include "auth/OAuth.h"
#include "obs/ObsCore.h"

#include <QColor>
#include <QObject>
#include <QString>
#include <functional>

class QWidget;

// Where libobs should send one stream.
struct StreamEndpoint {
	QString server;
	QString key;
};

// What the user typed for this broadcast (Settings > Stream).
struct StreamInfo {
	QString title;
	QString description;
	QString privacy; // youtube: public | unlisted | private
};

enum class LinkMethod {
	Login,     // "sign in with ..." (OAuth), the app gets the ingest URL itself
	StreamKey, // the user pastes a server + stream key once
};

// One streaming destination (YouTube, Facebook, TikTok, ...).
class Platform : public QObject {
	Q_OBJECT

public:
	using QObject::QObject;

	virtual QString id() const = 0;
	virtual QString name() const = 0;
	virtual QString badge() const = 0; // short label for the coloured square
	virtual QColor color() const = 0;
	virtual LinkMethod method() const = 0;

	// OAuth keys compiled into this build? (Login platforms only.)
	virtual bool configured() const { return true; }
	virtual bool isLinked() const = 0;
	virtual QString accountName() const { return {}; }

	// Starts linking. Login platforms open the browser; key platforms ask for
	// server + key. Ends with linkChanged() or linkFailed().
	virtual void link(QWidget *parent) = 0;
	virtual void unlink() = 0;

	// Asks for an ingest endpoint for a new broadcast. Ends with prepared() or
	// prepareFailed(). Called right before the stream starts.
	virtual void prepareStream(const StreamInfo &info) = 0;
	// Called after the stream stopped (end the broadcast if the API needs it).
	virtual void finishStream() {}

	// A current access token for this account (refreshed when needed), for
	// live.studio's cloud save. Login platforms only; never shows an error itself.
	virtual void cloudToken(std::function<void(const QString &token)> ok, std::function<void(const QString &error)> fail)
	{
		Q_UNUSED(ok);
		fail(QStringLiteral("هالحساب ما بيدعم الحفظ"));
	}

	virtual Canvas defaultCanvas() const { return Canvas::Wide; }
	// Highest video bitrate (kbps) the platform takes reliably; 0 = no limit.
	// Platforms sharing a canvas share one encoder, so the lowest limit wins.
	virtual int maxVideoKbps() const { return 0; }

	// Per-destination choices, stored in Settings.
	bool enabled() const;
	void setEnabled(bool on);
	Canvas canvas() const;
	void setCanvas(Canvas c);

signals:
	void linkChanged();
	void linkFailed(const QString &message);
	// Shown while linking, e.g. a device code the user must type.
	void linkProgress(const QString &message);
	void prepared(const StreamEndpoint &endpoint);
	void prepareFailed(const QString &message);

protected:
	// Token helpers for OAuth platforms.
	TokenSet loadTokens() const;
	void saveTokens(const TokenSet &t);
	void clearTokens();
	QString setting(const QString &name, const QString &def = {}) const;
	void setSetting(const QString &name, const QString &value);
};
