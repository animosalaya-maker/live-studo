#include "Platform.h"

#include "app/Settings.h"
#include "auth/TokenStore.h"

bool Platform::enabled() const
{
	return Settings::get().flag("dest/" + id() + "/enabled", true);
}

void Platform::setEnabled(bool on)
{
	Settings::get().setValue("dest/" + id() + "/enabled", on);
}

Canvas Platform::canvas() const
{
	const QString v = Settings::get().text("dest/" + id() + "/canvas", defaultCanvas() == Canvas::Tall ? "tall" : "wide");
	return v == "tall" ? Canvas::Tall : Canvas::Wide;
}

void Platform::setCanvas(Canvas c)
{
	Settings::get().setValue("dest/" + id() + "/canvas", c == Canvas::Tall ? "tall" : "wide");
}

TokenSet Platform::loadTokens() const
{
	return TokenSet::fromJson(TokenStore::read("oauth/" + id()));
}

void Platform::saveTokens(const TokenSet &t)
{
	TokenStore::write("oauth/" + id(), t.toJson());
}

void Platform::clearTokens()
{
	TokenStore::remove("oauth/" + id());
}

QString Platform::setting(const QString &name, const QString &def) const
{
	return Settings::get().text("acc/" + id() + "/" + name, def);
}

void Platform::setSetting(const QString &name, const QString &value)
{
	Settings::get().setValue("acc/" + id() + "/" + name, value);
}

void Platform::setChatActive(bool on)
{
	if (m_chatActive == on)
		return;
	m_chatActive = on;
	emit chatStateChanged();
}

QString Platform::apiBase(const QString &real, const QString &mockPrefix)
{
	static const QString mock = qEnvironmentVariable("LS_API_MOCK");
	return mock.isEmpty() ? real : mock + mockPrefix;
}
