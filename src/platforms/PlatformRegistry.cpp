#include "PlatformRegistry.h"

#include "Facebook.h"
#include "KeyPlatform.h"
#include "Twitch.h"
#include "YouTube.h"

PlatformRegistry &PlatformRegistry::get()
{
	static PlatformRegistry r;
	return r;
}

PlatformRegistry::PlatformRegistry()
{
	m_platforms.append(new YouTube());
	m_platforms.append(new Facebook());
	m_platforms.append(new Twitch());

	m_platforms.append(new KeyPlatform(
		{"tiktok", QStringLiteral("تيك توك"), "TT", QColor("#25f4ee"), QString(),
		 QStringLiteral("لحسابات تيك توك يلي عندها صلاحية البث بمفتاح.\n"
				"خود عنوان الخادم ومفتاح البث من تيك توك والصقهن هون مرة وحدة.\n"
				"تسجيل الدخول بحساب تيك توك بيتفعّل بعد ما توافق تيك توك على الشراكة."),
		 Canvas::Tall, 6000}));
	m_platforms.append(new KeyPlatform(
		{"kick", QStringLiteral("كيك"), "K", QColor("#53fc18"),
		 QStringLiteral("rtmps://fa723fc1b171.global-contribute.live-video.net:443/app/"),
		 QStringLiteral("١. افتح موقع كيك وادخل على لوحة التحكم: Creator Dashboard\n"
				"٢. من الإعدادات افتح صفحة: Stream URL & Key\n"
				"٣. انسخ مفتاح البث Stream Key والصقه هون.\n"
				"عنوان الخادم محطوط تلقائياً، ما بدك تعمل شي تاني."),
		 Canvas::Wide, 8000}));
	m_platforms.append(new KeyPlatform(
		{"instagram", QStringLiteral("إنستغرام"), "IG", QColor("#e1306c"), QString(),
		 QStringLiteral("١. افتح إنستغرام على الكمبيوتر واضغط إنشاء ثم لايف\n"
				"٢. انسخ عنوان البث ومفتاح البث والصقهن هون.\n"
				"انتبه: إنستغرام بيعطي مفتاح جديد لكل بث."),
		 Canvas::Tall, 4000}));
	m_platforms.append(new KeyPlatform({"custom", QStringLiteral("خادم RTMP مخصص"), "RTMP", QColor("#f6c24a"),
					   QString(), QStringLiteral("أي خادم بيقبل RTMP أو RTMPS."), Canvas::Wide}));
}

Platform *PlatformRegistry::byId(const QString &id) const
{
	for (Platform *p : m_platforms)
		if (p->id() == id)
			return p;
	return nullptr;
}

QList<Platform *> PlatformRegistry::active() const
{
	QList<Platform *> out;
	for (Platform *p : m_platforms)
		if (p->isLinked() && p->enabled())
			out.append(p);
	return out;
}
