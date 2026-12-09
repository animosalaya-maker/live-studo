#include "KeyPlatform.h"

#include "auth/TokenStore.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

KeyPlatform::KeyPlatform(const Info &info, QObject *parent) : Platform(parent), m_info(info) {}

QString KeyPlatform::server() const
{
	return setting("server", m_info.defaultServer);
}

bool KeyPlatform::isLinked() const
{
	return !TokenStore::read("key/" + id()).isEmpty() && !server().isEmpty();
}

QString KeyPlatform::accountName() const
{
	return isLinked() ? QStringLiteral("المفتاح محفوظ، بيشتغل تلقائياً مع كل بث") : QString();
}

void KeyPlatform::setCredentials(const QString &srv, const QString &key)
{
	setSetting("server", srv.trimmed());
	TokenStore::write("key/" + id(), key.trimmed());
	emit linkChanged();
}

void KeyPlatform::link(QWidget *parent)
{
	QDialog dlg(parent);
	dlg.setWindowTitle(QStringLiteral("ربط %1").arg(name()));
	dlg.setMinimumWidth(520);
	auto *layout = new QVBoxLayout(&dlg);

	if (!m_info.help.isEmpty()) {
		auto *help = new QLabel(m_info.help);
		help->setWordWrap(true);
		help->setObjectName("hint");
		layout->addWidget(help);
	}

	auto *form = new QFormLayout();
	auto *serverEdit = new QLineEdit(server());
	serverEdit->setLayoutDirection(Qt::LeftToRight);
	serverEdit->setPlaceholderText("rtmp://…  /  rtmps://…");
	auto *keyEdit = new QLineEdit(TokenStore::read("key/" + id()));
	keyEdit->setLayoutDirection(Qt::LeftToRight);
	keyEdit->setEchoMode(QLineEdit::Password);
	keyEdit->setPlaceholderText(QStringLiteral("الصق مفتاح البث هون"));
	// Platforms with a fixed ingest (Kick) only ask for the key.
	if (m_info.defaultServer.isEmpty())
		form->addRow(QStringLiteral("عنوان الخادم"), serverEdit);
	else
		serverEdit->hide();
	form->addRow(QStringLiteral("مفتاح البث"), keyEdit);
	QLineEdit *userEdit = nullptr;
	if (!m_info.userLabel.isEmpty()) {
		userEdit = new QLineEdit(setting("username"));
		userEdit->setLayoutDirection(Qt::LeftToRight);
		userEdit->setPlaceholderText("@name");
		form->addRow(m_info.userLabel, userEdit);
	}
	layout->addLayout(form);
	auto *once = new QLabel(QStringLiteral("بتحطه مرة وحدة بس. بينحفظ بأمان على جهازك وبيشتغل تلقائياً مع كل بث."));
	once->setObjectName("hint");
	once->setWordWrap(true);
	layout->addWidget(once);

	auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel);
	buttons->button(QDialogButtonBox::Save)->setText(QStringLiteral("حفظ"));
	buttons->button(QDialogButtonBox::Cancel)->setText(QStringLiteral("إلغاء"));
	QObject::connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
	QObject::connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
	layout->addWidget(buttons);

	if (dlg.exec() != QDialog::Accepted)
		return;
	if (serverEdit->text().trimmed().isEmpty() || keyEdit->text().trimmed().isEmpty()) {
		emit linkFailed(QStringLiteral("لازم تكتب عنوان الخادم ومفتاح البث."));
		return;
	}
	if (userEdit)
		setSetting("username", userEdit->text().trimmed());
	setCredentials(serverEdit->text(), keyEdit->text());
}

void KeyPlatform::unlink()
{
	TokenStore::remove("key/" + id());
	if (m_info.defaultServer.isEmpty())
		setSetting("server", {});
	emit linkChanged();
}

void KeyPlatform::prepareStream(const StreamInfo &)
{
	const QString key = TokenStore::read("key/" + id());
	if (key.isEmpty() || server().isEmpty()) {
		emit prepareFailed(QStringLiteral("%1: حط عنوان الخادم والمفتاح من الإعدادات ← الحسابات.").arg(name()));
		return;
	}
	emit prepared({server(), key});
}
