#pragma once

// The parts of obs-browser's panel API (plugins/obs-browser/panel/browser-panel.hpp,
// GPL-2.0, same as this app) that live.studio uses to show web pages inside
// the app. The obs-browser module implements these classes; we only call them.
// Deliberately not run through moc: signals are connected by name.

#include <obs-module.h>
#include <util/platform.h>
#include <util/util.hpp>

#include <QWidget>
#include <functional>
#include <string>

struct QCefCookieManager {
	virtual ~QCefCookieManager() {}
	virtual bool DeleteCookies(const std::string &url, const std::string &name) = 0;
	virtual bool SetStoragePath(const std::string &storage_path, bool persist_session_cookies = false) = 0;
	virtual bool FlushStore() = 0;
	typedef std::function<void(bool)> cookie_exists_cb;
	virtual void CheckForCookie(const std::string &site, const std::string &cookie, cookie_exists_cb callback) = 0;
};

class QCefWidget : public QWidget {
	Q_OBJECT
protected:
	inline QCefWidget(QWidget *parent) : QWidget(parent) {}

public:
	virtual void setURL(const std::string &url) = 0;
	virtual void setStartupScript(const std::string &script) = 0;
	virtual void allowAllPopups(bool allow) = 0;
	virtual void closeBrowser() = 0;
	virtual void reloadPage() = 0;
	virtual bool zoomPage(int direction) = 0;
	virtual void executeJavaScript(const std::string &script) = 0;
signals:
	void titleChanged(const QString &title);
	void urlChanged(const QString &url);
};

struct QCef {
	virtual ~QCef() {}
	virtual bool init_browser(void) = 0;
	virtual bool initialized(void) = 0;
	virtual bool wait_for_browser_init(void) = 0;
	virtual QCefWidget *create_widget(QWidget *parent, const std::string &url, QCefCookieManager *cookie_manager = nullptr) = 0;
	virtual QCefCookieManager *create_cookie_manager(const std::string &storage_path, bool persist_session_cookies = false) = 0;
	virtual BPtr<char> get_cookie_path(const std::string &storage_path) = 0;
	virtual void add_popup_whitelist_url(const std::string &url, QObject *obj) = 0;
	virtual void add_force_popup_url(const std::string &url, QObject *obj) = 0;
};

// nullptr when the browser module is missing (e.g. a build without it)
static inline QCef *obs_browser_init_panel(void)
{
	obs_module_t *mod = obs_get_module("obs-browser");
	void *lib = mod ? obs_get_module_lib(mod) : nullptr;
	if (!lib)
		return nullptr;
	auto create = (QCef * (*)(void)) os_dlsym(lib, "obs_browser_create_qcef");
	return create ? create() : nullptr;
}
