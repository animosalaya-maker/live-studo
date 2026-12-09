#include "ChatPanel.h"

#include "Theme.h"
#include "obs/OutputManager.h"
#include "platforms/PlatformRegistry.h"

#include <QCloseEvent>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QShowEvent>
#include <QSplitter>
#include <QStackedWidget>
#include <QTextBrowser>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

static const int kMaxEntries = 400;
static const int kTimeoutSeconds = 300;

static Platform *platformOf(const QString &id)
{
	return PlatformRegistry::get().byId(id);
}

ChatPanel::ChatPanel(QWidget *parent) : QFrame(parent)
{
	setObjectName("panel");
	setWindowTitle(QStringLiteral("تعليقات البث — Livey Studio"));
	auto *v = new QVBoxLayout(this);
	v->setContentsMargins(10, 8, 10, 8);
	v->setSpacing(6);

	auto *head = new QHBoxLayout();
	m_title = new QLabel(QStringLiteral("تعليقات البث")); // the tab names it while it is inside the main window
	m_title->setObjectName("panelTitle");
	m_title->hide();
	head->addWidget(m_title);
	m_state = new QLabel();
	m_state->setWordWrap(true);
	head->addWidget(m_state, 1);
	m_pop = new QToolButton();
	m_pop->setObjectName("icon");
	m_pop->setText(QStringLiteral("⧉"));
	m_pop->setFixedSize(26, 26);
	m_pop->setToolTip(QStringLiteral("افتح التعليقات بنافذة لحالها (مثلاً على شاشة تانية)"));
	connect(m_pop, &QToolButton::clicked, this, [this]() {
		if (isWindow())
			dockBack();
		else
			popOut();
	});
	head->addWidget(m_pop);
	v->addLayout(head);

	m_view = new QTextBrowser();
	m_view->setOpenLinks(false);
	m_view->setOpenExternalLinks(false);
	m_view->setMinimumHeight(80);
	connect(m_view, &QTextBrowser::anchorClicked, this, &ChatPanel::onLink);
	m_empty = new QLabel(QStringLiteral("لما تبلّش البث، تعليقات يوتيوب وتويتش وفيسبوك بتطلع هون مع بعض. "
					    "من كل تعليق فيك: ترد، تحذفه، تمنع صاحبه يكتب 5 دقايق، أو تحظره."));
	m_empty->setWordWrap(true);
	m_empty->setAlignment(Qt::AlignCenter);
	v->addWidget(m_empty, 1);
	v->addWidget(m_view, 1);
	m_view->hide();

	m_replyBar = new QWidget();
	auto *rb = new QHBoxLayout(m_replyBar);
	rb->setContentsMargins(0, 0, 0, 0);
	m_replyLabel = new QLabel();
	m_replyLabel->setWordWrap(true);
	auto *cancel = new QToolButton();
	cancel->setObjectName("icon");
	cancel->setText(QStringLiteral("✕"));
	cancel->setFixedSize(22, 22);
	cancel->setToolTip(QStringLiteral("إلغاء الرد"));
	connect(cancel, &QToolButton::clicked, this, [this]() { setReply(nullptr); });
	rb->addWidget(m_replyLabel, 1);
	rb->addWidget(cancel);
	m_replyBar->hide();
	v->addWidget(m_replyBar);

	m_target = new QComboBox();
	m_target->setToolTip(QStringLiteral("وين ينبعت ردّك"));
	connect(m_target, qOverload<int>(&QComboBox::activated), this, [this]() { m_chosenTarget = m_target->currentData().toString(); });
	v->addWidget(m_target);
	auto *row = new QHBoxLayout();
	m_input = new QLineEdit();
	m_input->setPlaceholderText(QStringLiteral("اكتب تعليق أو رد…"));
	m_input->setMaxLength(500);
	m_send = new QPushButton(QStringLiteral("ابعت"));
	connect(m_input, &QLineEdit::returnPressed, this, &ChatPanel::send);
	connect(m_send, &QPushButton::clicked, this, &ChatPanel::send);
	row->addWidget(m_input, 1);
	row->addWidget(m_send);
	v->addLayout(row);

	for (Platform *p : PlatformRegistry::get().all()) {
		connect(p, &Platform::chatMessage, this, &ChatPanel::add);
		connect(p, &Platform::chatRemoved, this, &ChatPanel::markRemoved);
		connect(p, &Platform::chatNotice, this, &ChatPanel::addNotice);
		connect(p, &Platform::chatStateChanged, this, [this]() {
			refreshTargets();
			refreshState();
			rerender(); // the actions only show while that platform's chat is open
		});
	}
	connect(&OutputManager::get(), &OutputManager::streamingChanged, this, [this](bool on) {
		if (on) {
			if (!m_entries.isEmpty())
				addNotice(QStringLiteral("—— بث جديد ——"), false);
			// say once where comments cannot come from
			for (Platform *p : PlatformRegistry::get().active())
				if (!(p->chatCaps() & ChatRead))
					addNotice(p->name() + ": " + p->chatLimit(), false);
		}
		refreshState();
	});
	connect(Theme::notifier(), &Theme::Notifier::changed, this, [this]() {
		rerender();
		refreshState();
	});
	refreshTargets();
	refreshState();
}

ChatPanel::Entry *ChatPanel::find(int key)
{
	for (Entry &e : m_entries)
		if (e.key == key)
			return &e;
	return nullptr;
}

void ChatPanel::refreshState()
{
	QStringList on;
	for (Platform *p : PlatformRegistry::get().all())
		if (p->chatActive())
			on << p->name();
	const Theme::Palette &t = Theme::current();
	if (!on.isEmpty())
		m_state->setText(QStringLiteral("<span style='color:%1'>●</span> عم تستقبل من: %2").arg(Theme::ok.name(), on.join(QStringLiteral("، "))));
	else if (OutputManager::get().streaming())
		m_state->setText(QStringLiteral("عم نستنى التعليقات تفتح…"));
	else
		m_state->setText(QString());
	m_state->setStyleSheet(QStringLiteral("color:%1;font-size:11px;").arg(t.muted.name()));
	m_empty->setStyleSheet(QStringLiteral("color:%1;padding:12px;").arg(t.muted.name()));
	m_view->document()->setDefaultStyleSheet(
		QStringLiteral("a { color:%1; text-decoration:none; } .who { color:%2; font-weight:bold; } .muted { color:%1; }")
			.arg(t.muted.name(), t.accentText.name()));
}

void ChatPanel::refreshTargets()
{
	m_target->clear();
	QList<Platform *> can;
	for (Platform *p : PlatformRegistry::get().all())
		if (p->chatActive() && (p->chatCaps() & ChatSend))
			can << p;
	if (can.size() > 1)
		m_target->addItem(QStringLiteral("كل المنصات"), QString());
	for (Platform *p : can)
		m_target->addItem(p->name(), p->id());
	m_target->setCurrentIndex(std::max(0, m_target->findData(m_chosenTarget)));
	const bool any = !can.isEmpty();
	m_input->setEnabled(any);
	m_send->setEnabled(any);
	m_target->setVisible(can.size() > 1 && !m_replyKey);
	m_input->setPlaceholderText(any ? QStringLiteral("اكتب تعليق أو رد…") : QStringLiteral("بتقدر ترد وقت البث"));
	if (m_replyKey) {
		const Entry *e = find(m_replyKey);
		if (!e || !platformOf(e->m.platform)->chatActive())
			setReply(nullptr);
	}
}

QString ChatPanel::html(const Entry &e) const
{
	if (e.notice) {
		const QColor c = e.error ? Theme::live : Theme::current().muted;
		return QStringLiteral("<p dir='rtl' style='margin:3px 0;color:%1;font-size:11px'>%2</p>").arg(c.name(), e.m.text.toHtmlEscaped());
	}
	Platform *p = platformOf(e.m.platform);
	const QString badge = QStringLiteral("<span style='background:%1;color:#ffffff;font-size:10px;font-weight:bold'>&nbsp;%2&nbsp;</span>")
				      .arg(p ? p->color().name() : QStringLiteral("#666666"), p ? p->badge().toHtmlEscaped() : QString());
	QString who = e.m.author.toHtmlEscaped();
	if (e.m.owner)
		who = QStringLiteral("👑 ") + who;
	else if (e.m.mod)
		who = QStringLiteral("🛡 ") + who;
	const QString text = e.removed ? QStringLiteral("<span class='muted'><i>(انشال هالتعليق)</i></span>") : e.m.text.toHtmlEscaped();
	QString actions;
	const int caps = p ? p->chatCaps() : 0;
	if (!e.removed && p && p->chatActive()) {
		QStringList a;
		const QString k = QString::number(e.key);
		if (caps & ChatSend)
			a << QStringLiteral("<a href='r:%1'>رد</a>").arg(k);
		if (!e.m.owner) {
			if (caps & ChatDelete)
				a << QStringLiteral("<a href='d:%1'>حذف</a>").arg(k);
			if ((caps & ChatTimeout) && !e.m.authorId.isEmpty())
				a << QStringLiteral("<a href='t:%1'>مهلة</a>").arg(k);
			if ((caps & ChatBan) && !e.m.authorId.isEmpty())
				a << QStringLiteral("<a href='b:%1'>حظر</a>").arg(k);
		}
		if (!a.isEmpty())
			actions = QStringLiteral("<br><span style='font-size:12px'>%1</span>").arg(a.join(QStringLiteral("&nbsp;&nbsp;·&nbsp;&nbsp;")));
	}
	return QStringLiteral("<p dir='rtl' style='margin:5px 0'>%1&#x200F; <span class='who'>%2</span>&#x200F;: %3%4</p>").arg(badge, who, text, actions);
}

void ChatPanel::appendHtml(const QString &h)
{
	QScrollBar *bar = m_view->verticalScrollBar();
	const bool atEnd = bar->value() >= bar->maximum() - 8;
	m_view->append(h);
	if (atEnd)
		bar->setValue(bar->maximum());
}

void ChatPanel::rerender()
{
	QScrollBar *bar = m_view->verticalScrollBar();
	const bool atEnd = bar->value() >= bar->maximum() - 8;
	const int pos = bar->value();
	QString all;
	for (const Entry &e : m_entries)
		all += html(e);
	m_view->setHtml(all);
	bar->setValue(atEnd ? bar->maximum() : pos);
}

void ChatPanel::add(const ChatMessage &m)
{
	for (const Entry &e : m_entries) // the same comment read twice
		if (!e.notice && e.m.platform == m.platform && !m.id.isEmpty() && e.m.id == m.id)
			return;
	Entry e;
	e.key = m_nextKey++;
	e.m = m;
	m_entries.append(e);
	m_empty->hide();
	m_view->show();
	if (!isVisible() && !m.owner)
		emit unreadChanged(++m_unread);
	if (m_entries.size() > kMaxEntries) {
		m_entries.erase(m_entries.begin(), m_entries.begin() + (m_entries.size() - kMaxEntries));
		rerender();
	} else {
		appendHtml(html(m_entries.last()));
	}
}

void ChatPanel::addNotice(const QString &text, bool error)
{
	Entry e;
	e.key = m_nextKey++;
	e.notice = true;
	e.error = error;
	e.m.text = text;
	m_entries.append(e);
	m_empty->hide();
	m_view->show();
	appendHtml(html(e));
}

void ChatPanel::markRemoved(const QString &id, const QString &authorId)
{
	auto *p = qobject_cast<Platform *>(sender());
	bool changed = false;
	for (Entry &e : m_entries) {
		if (e.notice || e.removed || (p && e.m.platform != p->id()))
			continue;
		if ((!id.isEmpty() && e.m.id == id) || (!authorId.isEmpty() && e.m.authorId == authorId)) {
			e.removed = true;
			changed = true;
		}
	}
	if (changed)
		rerender();
}

void ChatPanel::onLink(const QUrl &url)
{
	const QString s = url.toString();
	const QString kind = s.section(':', 0, 0);
	Entry *e = find(s.section(':', 1).toInt());
	if (!e || e->notice)
		return;
	Platform *p = platformOf(e->m.platform);
	if (!p || !p->chatActive()) {
		addNotice(QStringLiteral("البث على %1 خلص.").arg(p ? p->name() : QString()), true);
		return;
	}
	const ChatMessage m = e->m; // e may go away while a dialog is open
	if (kind == "r") {
		setReply(e);
	} else if (kind == "d") {
		p->deleteChat(m);
	} else if (kind == "t") {
		p->banChat(m, kTimeoutSeconds);
	} else if (kind == "b") {
		QMessageBox box(QMessageBox::Question, QStringLiteral("حظر"),
				QStringLiteral("تحظر «%1» من تعليقات بثك على %2؟ ما عاد بيقدر يكتب.").arg(m.author, p->name()),
				QMessageBox::NoButton, this);
		QPushButton *yes = box.addButton(QStringLiteral("احظر"), QMessageBox::AcceptRole);
		box.setDefaultButton(box.addButton(QStringLiteral("لا"), QMessageBox::RejectRole));
		box.exec();
		if (box.clickedButton() == yes)
			p->banChat(m, 0);
	}
}

void ChatPanel::setReply(const Entry *e)
{
	m_replyKey = e ? e->key : 0;
	if (e) {
		Platform *p = platformOf(e->m.platform);
		m_replyLabel->setText(QStringLiteral("↩ عم ترد على <b>%1</b> (%2): <span style='color:%3'>%4</span>")
					      .arg(e->m.author.toHtmlEscaped(), p ? p->name() : QString(), Theme::current().muted.name(),
						   e->m.text.left(60).toHtmlEscaped()));
		m_input->setFocus();
	}
	m_replyBar->setVisible(e);
	refreshTargets();
}

void ChatPanel::send()
{
	const QString text = m_input->text().trimmed();
	if (text.isEmpty())
		return;
	if (m_replyKey) {
		const Entry *e = find(m_replyKey);
		Platform *p = e ? platformOf(e->m.platform) : nullptr;
		if (!p || !p->chatActive()) {
			addNotice(QStringLiteral("ما فينا نرد، البث على هالمنصة خلص."), true);
			return;
		}
		p->sendChat(text, e->m);
		setReply(nullptr);
	} else {
		const QString target = m_target->currentData().toString();
		int sent = 0;
		for (Platform *p : PlatformRegistry::get().all())
			if (p->chatActive() && (p->chatCaps() & ChatSend) && (target.isEmpty() || target == p->id())) {
				p->sendChat(text, {});
				sent++;
			}
		if (!sent)
			return;
	}
	m_input->clear();
}

void ChatPanel::popOut()
{
	m_home = parentWidget();
	if (auto *stack = qobject_cast<QStackedWidget *>(m_home))
		m_homeIndex = stack->indexOf(this);
	else if (auto *split = qobject_cast<QSplitter *>(m_home))
		m_homeIndex = split->indexOf(this);
	else
		return;
	const QSize size(std::max(width(), 360), std::max(height(), 560));
	setParent(nullptr, Qt::Window);
	resize(size);
	m_title->show();
	m_pop->setToolTip(QStringLiteral("رجّع التعليقات لجوّا الواجهة"));
	show();
	emit poppedOut();
}

void ChatPanel::dockBack()
{
	if (!isWindow() || !m_home)
		return;
	if (auto *stack = qobject_cast<QStackedWidget *>(m_home))
		stack->insertWidget(std::max(0, m_homeIndex), this);
	else if (auto *split = qobject_cast<QSplitter *>(m_home))
		split->insertWidget(std::max(0, m_homeIndex), this);
	m_title->hide();
	m_pop->setToolTip(QStringLiteral("افتح التعليقات بنافذة لحالها (مثلاً على شاشة تانية)"));
	show();
	emit docked();
}

void ChatPanel::showEvent(QShowEvent *e)
{
	QFrame::showEvent(e);
	if (m_unread) {
		m_unread = 0;
		emit unreadChanged(0);
	}
}

void ChatPanel::closeEvent(QCloseEvent *e)
{
	if (isWindow() && m_home) { // closing the popped-out window puts it back
		e->ignore();
		dockBack();
		return;
	}
	QFrame::closeEvent(e);
}
