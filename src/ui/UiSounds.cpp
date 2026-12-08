#include "UiSounds.h"

#include "app/Settings.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSlider>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QHash>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPointer>
#include <QProcess>
#include <QStandardPaths>
#include <QTabBar>
#include <QtEndian>
#include <cmath>
#include <random>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#endif

namespace {

constexpr int kRate = 44100;
constexpr double kPi = 3.14159265358979323846;

// ------------------------------------------------------------ synthesis
// A small offline copy of the WebAudio graph Dismo uses (src/lib/hover-tick.ts):
// oscillators and filtered noise bursts, each through an exponential envelope.

struct Buffer {
	std::vector<double> s = std::vector<double>(int(kRate * 0.16), 0.0);
	void add(int i, double v)
	{
		if (i >= 0 && i < int(s.size()))
			s[i] += v;
	}
};

// gain: 0.0001 at t, exponential rise to `peak` over `attack`, exponential fall to 0.0001 over `decay`
double envelope(double x, double peak, double attack, double decay)
{
	peak = std::max(0.0002, peak);
	if (x < 0)
		return 0;
	if (x < attack)
		return 0.0001 * std::pow(peak / 0.0001, x / attack);
	if (x < attack + decay)
		return peak * std::pow(0.0001 / peak, (x - attack) / decay);
	return 0.0;
}

enum class Wave { Sine, Square, Triangle };

// band-limited like WebAudio's oscillators (sum of odd harmonics below Nyquist)
double wave(Wave w, double phase, double freq)
{
	if (w == Wave::Sine)
		return std::sin(phase);
	double v = 0;
	for (int k = 1; k * freq < kRate / 2.0; k += 2) {
		if (w == Wave::Square)
			v += std::sin(k * phase) / k;
		else
			v += ((k / 2) % 2 ? -1.0 : 1.0) * std::sin(k * phase) / (double(k) * k);
	}
	return w == Wave::Square ? v * 4 / kPi : v * 8 / (kPi * kPi);
}

void tone(Buffer &b, double t, Wave w, double f0, double f1, double glide, double peak, double decay, double attack = 0.002)
{
	const int start = int(t * kRate);
	const int len = int((attack + decay + 0.02) * kRate);
	double phase = 0;
	for (int i = 0; i < len; i++) {
		const double x = double(i) / kRate;
		const double f = x < glide ? f0 * std::pow(f1 / f0, x / glide) : f1;
		phase += 2 * kPi * f / kRate;
		b.add(start + i, wave(w, phase, f) * envelope(x, peak, attack, decay));
	}
}

enum class Filter { HighPass, BandPass };

void burst(Buffer &b, double t, Filter kind, double freq, double q, double peak, double decay)
{
	static std::mt19937 rng(7);
	std::uniform_real_distribution<double> uni(-1.0, 1.0);
	// RBJ biquad, as WebAudio's BiquadFilterNode (highpass Q is in dB there)
	const double w0 = 2 * kPi * freq / kRate;
	const double qLin = kind == Filter::HighPass ? std::pow(10.0, q / 20.0) : q;
	const double alpha = std::sin(w0) / (2 * qLin), cw = std::cos(w0);
	double b0, b1, b2;
	const double a0 = 1 + alpha, a1 = -2 * cw, a2 = 1 - alpha;
	if (kind == Filter::HighPass) {
		b0 = (1 + cw) / 2;
		b1 = -(1 + cw);
		b2 = (1 + cw) / 2;
	} else {
		b0 = alpha;
		b1 = 0;
		b2 = -alpha;
	}
	double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
	const int start = int(t * kRate);
	const int len = int((decay + 0.03) * kRate);
	for (int i = 0; i < len; i++) {
		const double x0 = uni(rng);
		const double y0 = (b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2) / a0;
		x2 = x1;
		x1 = x0;
		y2 = y1;
		y1 = y0;
		b.add(start + i, y0 * envelope(double(i) / kRate, peak, 0.001, decay));
	}
}

Buffer synth(int id, double vol)
{
	Buffer b;
	const double v = 0.35 * vol;
	switch (id) {
	case 2: // glass: a short bright ping
		tone(b, 0, Wave::Sine, 3400, 3300, 0.05, v * 0.8, 0.07);
		tone(b, 0, Wave::Sine, 6800, 6600, 0.03, v * 0.25, 0.03);
		break;
	case 3: // wood: a dry knock
		tone(b, 0, Wave::Triangle, 900, 520, 0.03, v, 0.05);
		burst(b, 0, Filter::BandPass, 1800, 1.2, v * 0.45, 0.018);
		break;
	case 4: // game menu: two quick metallic blips
		tone(b, 0, Wave::Square, 1500, 1500, 0.01, v * 0.9, 0.025);
		tone(b, 0.032, Wave::Square, 2250, 2250, 0.01, v * 0.8, 0.03);
		break;
	case 5: // bubble: a rising pop
		tone(b, 0, Wave::Sine, 520, 1500, 0.04, v, 0.06, 0.004);
		break;
	case 6: // keyboard: a mechanical click
		burst(b, 0, Filter::HighPass, 2600, 0.7, v * 0.9, 0.012);
		burst(b, 0.006, Filter::BandPass, 4200, 3, v * 0.5, 0.02);
		tone(b, 0, Wave::Triangle, 260, 200, 0.02, v * 0.35, 0.03);
		break;
	default: // 1: soft click
		tone(b, 0, Wave::Triangle, 2100, 1250, 0.028, v, 0.045, 0.003);
		burst(b, 0, Filter::HighPass, 5000, 0.7, v * 0.18, 0.01);
	}
	return b;
}

QByteArray wav(const Buffer &b)
{
	// drop the silent tail
	int n = int(b.s.size());
	while (n > 1 && std::abs(b.s[n - 1]) < 1e-5)
		n--;
	QByteArray pcm(n * 2, Qt::Uninitialized);
	auto *out = reinterpret_cast<qint16 *>(pcm.data());
	for (int i = 0; i < n; i++)
		out[i] = qToLittleEndian(qint16(std::clamp(b.s[i], -1.0, 1.0) * 32767));

	QByteArray h;
	auto u32 = [&](quint32 v) {
		v = qToLittleEndian(v);
		h.append(reinterpret_cast<const char *>(&v), 4);
	};
	auto u16 = [&](quint16 v) {
		v = qToLittleEndian(v);
		h.append(reinterpret_cast<const char *>(&v), 2);
	};
	h.append("RIFF");
	u32(36 + pcm.size());
	h.append("WAVEfmt ");
	u32(16);
	u16(1);         // PCM
	u16(1);         // mono
	u32(kRate);
	u32(kRate * 2); // byte rate
	u16(2);         // block align
	u16(16);        // bits
	h.append("data");
	u32(pcm.size());
	return h + pcm;
}

// ------------------------------------------------------------ playback

struct State {
	bool enabled = true;
	int style = 4;
	int volume = 35;
	QByteArray sound;   // current hover sound (WAV in memory)
	QByteArray preview; // kept alive while it plays
	QElapsedTimer last;
	QPointer<QObject> lastTarget;
	QHash<QObject *, int> lastRow; // item views: the row under the mouse
};

State &state()
{
	static State s;
	return s;
}

void play(QByteArray &data)
{
#ifdef _WIN32
	PlaySoundW(reinterpret_cast<LPCWSTR>(data.constData()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
#else
	// development builds on Linux: hand it to the sound server
	static const QString file = [] {
		const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation);
		QDir().mkpath(dir);
		return dir + "/hover-tick.wav";
	}();
	static QByteArray written;
	if (written != data) {
		QFile f(file);
		if (f.open(QIODevice::WriteOnly))
			f.write(data);
		written = data;
	}
	static const QString player = !QStandardPaths::findExecutable("paplay").isEmpty() ? "paplay" : "aplay";
	QProcess::startDetached(player, player == "aplay" ? QStringList{"-q", file} : QStringList{file});
#endif
}

// the async player reads from our buffer while it plays: stop it before the buffer changes
void stop()
{
#ifdef _WIN32
	PlaySoundW(nullptr, nullptr, 0);
#endif
}

void tick()
{
	State &s = state();
	if (!s.enabled || s.sound.isEmpty())
		return;
	if (s.last.isValid() && s.last.elapsed() < 40) // sweeping fast over a list: no machine-gun
		return;
	s.last.restart();
	play(s.sound);
}

bool pressable(QWidget *w)
{
	if (!w->isEnabled())
		return false;
	if (w->property("noTick").toBool())
		return false;
	return qobject_cast<QAbstractButton *>(w) || qobject_cast<QComboBox *>(w) || qobject_cast<QAbstractSlider *>(w);
}

class HoverFilter : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *obj, QEvent *ev) override
	{
		State &s = state();
		if (!s.enabled)
			return false;
		switch (ev->type()) {
		case QEvent::Enter: {
			auto *w = qobject_cast<QWidget *>(obj);
			if (w && pressable(w) && s.lastTarget != w) {
				s.lastTarget = w;
				tick();
			}
			break;
		}
		case QEvent::Leave:
			if (s.lastTarget == obj)
				s.lastTarget = nullptr;
			s.lastRow.remove(obj);
			break;
		case QEvent::MouseMove:
		case QEvent::HoverMove: {
			// menus, menu bar, tab bars and list rows: tick when the item under the mouse changes
			const QPoint pos = ev->type() == QEvent::MouseMove ? static_cast<QMouseEvent *>(ev)->position().toPoint()
									  : static_cast<QHoverEvent *>(ev)->position().toPoint();
			int item = -1;
			if (auto *m = qobject_cast<QMenu *>(obj)) {
				QAction *a = m->actionAt(pos);
				item = a && a->isEnabled() && !a->isSeparator() ? m->actions().indexOf(a) : -1;
			} else if (auto *mb = qobject_cast<QMenuBar *>(obj)) {
				QAction *a = mb->actionAt(pos);
				item = a && a->isEnabled() ? mb->actions().indexOf(a) : -1;
			} else if (auto *tb = qobject_cast<QTabBar *>(obj)) {
				item = tb->tabAt(pos);
			} else if (auto *view = qobject_cast<QAbstractItemView *>(obj ? obj->parent() : nullptr);
				   view && obj == view->viewport()) {
				const QModelIndex idx = view->indexAt(pos);
				item = idx.isValid() && (idx.flags() & Qt::ItemIsEnabled) ? idx.row() : -1;
			} else {
				break;
			}
			const int before = s.lastRow.value(obj, -1);
			s.lastRow.insert(obj, item);
			if (item >= 0 && item != before)
				tick();
			break;
		}
		default:
			break;
		}
		return false;
	}
};

} // namespace

QList<QPair<int, QString>> UiSounds::styles()
{
	return {
		{1, QStringLiteral("نقرة ناعمة")}, {2, QStringLiteral("زجاج")},   {3, QStringLiteral("خشب")},
		{4, QStringLiteral("قائمة ألعاب")}, {5, QStringLiteral("فقاعة")}, {6, QStringLiteral("كيبورد")},
	};
}

int UiSounds::defaultStyle()
{
	return 4;
}

void UiSounds::reload()
{
	State &s = state();
	Settings &set = Settings::get();
	s.enabled = set.flag("app/hover_sounds", true);
	s.style = std::clamp(set.integer("app/hover_sound", defaultStyle()), 1, 6);
	s.volume = std::clamp(set.integer("app/hover_volume", 35), 0, 100);
	stop();
	s.sound = wav(synth(s.style, s.volume / 100.0));
}

void UiSounds::install(QApplication &app)
{
	reload();
	app.installEventFilter(new HoverFilter(&app));
}

void UiSounds::preview(int style, int volume)
{
	State &s = state();
	stop();
	s.preview = wav(synth(std::clamp(style, 1, 6), std::clamp(volume, 0, 100) / 100.0));
	play(s.preview);
}
