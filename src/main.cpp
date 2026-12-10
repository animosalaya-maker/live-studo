#include "app/CloudSync.h"
#include "app/Settings.h"
#include "obs/ObsCore.h"
#include "obs/OutputManager.h"
#include "ui/MainWindow.h"
#include "ui/Theme.h"
#include "ui/UiSounds.h"

#include <QApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QLibraryInfo>
#include <QLocalServer>
#include <QLocalSocket>
#include <QMessageBox>
#include <QMutex>
#include <QThread>
#include <QTranslator>
#include <cstdarg>
#include <cstdio>
#ifdef _WIN32
#include <QWidget>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

// The app's own windows stay out of screen captures (like OBS's "hide from
// capture"): capturing the whole screen into the stream must not show the
// app itself, which would repeat the preview inside the preview.
// Windows 10 2004 and later; older Windows just ignore it.
class HideFromCapture : public QObject {
protected:
	bool eventFilter(QObject *o, QEvent *e) override
	{
		if (e->type() == QEvent::Show && o->isWidgetType()) {
			auto *w = static_cast<QWidget *>(o);
			if (w->isWindow())
				SetWindowDisplayAffinity(reinterpret_cast<HWND>(w->winId()), WDA_EXCLUDEFROMCAPTURE);
		}
		return false;
	}
};
#endif

// ---------------------------------------------------------------- logging

static QFile *g_log = nullptr;
static QMutex g_logMutex;

static void logHandler(int level, const char *format, va_list args, void *)
{
	char buf[8192];
	vsnprintf(buf, sizeof(buf), format, args);
	const char *tag = level <= LOG_ERROR ? "error" : level <= LOG_WARNING ? "warning" : level <= LOG_INFO ? "info" : "debug";
	const QByteArray line = QDateTime::currentDateTime().toString("hh:mm:ss.zzz").toUtf8() + " [" + tag + "] " + buf + "\n";
	QMutexLocker lock(&g_logMutex);
	if (g_log) {
		g_log->write(line);
		g_log->flush();
	}
#ifndef NDEBUG
	fputs(line.constData(), stderr);
#endif
}

static void openLog()
{
	const QString dir = Settings::configDir() + "/logs";
	QDir().mkpath(dir);
	// keep the last 10 logs
	QDir d(dir);
	const QStringList old = d.entryList({"*.txt"}, QDir::Files, QDir::Time);
	for (int i = 9; i < old.size(); i++)
		d.remove(old[i]);
	g_log = new QFile(d.filePath(QDateTime::currentDateTime().toString("yyyy-MM-dd hh-mm-ss") + ".txt"));
	if (!g_log->open(QIODevice::WriteOnly | QIODevice::Text)) {
		delete g_log;
		g_log = nullptr;
	}
	base_set_log_handler(logHandler, nullptr);
}

// ---------------------------------------------------------------- single instance

static const char *kInstanceName = "live.studio.instance";

// If live.studio is already open, hand it our arguments (e.g. --record from the
// desktop shortcut) and return true.
static bool forwardToRunningInstance(const QStringList &args)
{
	QLocalSocket sock;
	sock.connectToServer(kInstanceName);
	if (!sock.waitForConnected(300))
		return false;
	sock.write(args.join('\n').toUtf8());
	sock.flush();
	sock.waitForBytesWritten(1000);
	sock.disconnectFromServer();
	return true;
}

int main(int argc, char *argv[])
{
#ifdef __linux__
	// libobs renders with EGL on X11; Wayland previews need the X11 backend.
	if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM"))
		qputenv("QT_QPA_PLATFORM", "xcb");
#endif
	QApplication::setAttribute(Qt::AA_DontCreateNativeWidgetSiblings);
	QApplication app(argc, argv);
	QApplication::setApplicationName("live.studio");
	QApplication::setApplicationDisplayName("Livey Studio");
	QApplication::setApplicationVersion(LS_VERSION);
	QApplication::setOrganizationName(QString());
	QApplication::setLayoutDirection(Qt::RightToLeft);
	QApplication::setWindowIcon(QIcon(":/icons/app.png"));

	const QStringList args = app.arguments().mid(1);
#ifdef _WIN32
	// libobs finds its plugins and data relative to the working directory
	// (../../obs-plugins/64bit, ../../data), so always run from the exe folder,
	// also when started from a shortcut or another folder.
	QDir::setCurrent(QApplication::applicationDirPath());
	app.installEventFilter(new HideFromCapture);
#endif
	if (args.contains("--after-restart")) {
		// restarted by the app itself (e.g. scenes downloaded from the account):
		// wait for the old window to close instead of handing over to it
		for (int i = 0; i < 50; i++) {
			QLocalSocket probe;
			probe.connectToServer(kInstanceName);
			if (!probe.waitForConnected(100))
				break;
			probe.disconnectFromServer();
			QThread::msleep(200);
		}
	} else if (forwardToRunningInstance(args))
		return 0;

	// Arabic for Qt's own buttons (Yes/No, OK/Cancel, file dialogs).
	auto *qtTr = new QTranslator(&app);
	const QString trDir = QLibraryInfo::path(QLibraryInfo::TranslationsPath);
	if (qtTr->load("qtbase_ar", trDir) || qtTr->load("qtbase_ar", QApplication::applicationDirPath() + "/translations"))
		app.installTranslator(qtTr);

	Theme::apply(app);
	UiSounds::install(app);
	openLog();
	blog(LOG_INFO, "[live.studio] version %s, libobs %s", LS_VERSION, obs_get_version_string());

	// scenes downloaded from the account before the restart replace the local ones now
	CloudSync::applyPendingCollection();

	QString error;
	if (!ObsCore::get().startup(error)) {
		QMessageBox::critical(nullptr, "Livey Studio", error);
		ObsCore::get().shutdown();
		return 1;
	}

	int ret = 0;
	{
		MainWindow window;

		QLocalServer::removeServer(kInstanceName);
		QLocalServer server;
		server.listen(kInstanceName);
		QObject::connect(&server, &QLocalServer::newConnection, &window, [&server, &window]() {
			while (QLocalSocket *s = server.nextPendingConnection()) {
				QObject::connect(s, &QLocalSocket::readyRead, &window, [s, &window]() {
					window.handleCommands(QString::fromUtf8(s->readAll()).split('\n'));
				});
				QObject::connect(s, &QLocalSocket::disconnected, s, &QObject::deleteLater);
			}
		});

		window.show();
		window.handleCommands(args);
		ret = app.exec();
		OutputManager::get().shutdown();
	}

	ObsCore::get().shutdown();
	blog(LOG_INFO, "[live.studio] exit %d", ret);
	base_set_log_handler(nullptr, nullptr);
	if (g_log) {
		g_log->close();
		delete g_log;
	}
	return ret;
}
