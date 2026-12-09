# Livey Studio

<div dir="rtl">

برنامج بث مباشر لويندوز، مبني على محرّك **OBS (libobs)** بواجهة عربية ذهبية.

- **بث على كل المنصات بنفس الوقت** بكبسة وحدة: يوتيوب، فيسبوك، تويتش، تيك توك، كيك، إنستغرام وأي خادم RTMP.
- **تسجيل دخول مباشر** ليوتيوب وفيسبوك وتويتش، بدون نسخ مفاتيح البث. البرنامج بيعمل البث على حسابك تلقائياً.
- **شاشة عريضة 16:9 وشاشة طولية 9:16 مع بعض.** كل منصة بتاخد الشاشة المناسبة إلها، مثلاً يوتيوب عريض وتيك توك طولي، وكل ذلك ببث واحد.
- مشاهد ومصادر متل OBS: كاميرا، متصفح، صورة، فيديو، التقاط شاشة أو نافذة أو لعبة، نص، لون…
- خلاط صوت عمودي فيه:
  - رفع وتوطية الصوت، مع عدّاد مستوى؛
  - كتم؛
  - فلاتر: إزالة الضجيج، بوابة، ضاغط، تكبير، معادل…؛
  - إضافة وحذف صوت، واختيار المايك.
- تسجيل وإعادة فورية وكاميرا افتراضية.
- اختصار **«تسجيل فوري» (Ctrl+Alt+R)** بيفتح البرنامج وبيبلّش التسجيل بكبسة وحدة.

## التنزيل

كل تحديث على الفرع `main` بيبني البرنامج تلقائياً على GitHub Actions:

1. افتح **Actions ← build**.
2. افتح آخر تشغيل ناجح.
3. نزّل **live.studio-windows-installer**.

لما تعمل tag متل `v0.2.0`، المثبّت بينزل بقسم **Releases**.

## تفعيل «تسجيل الدخول» (مرة وحدة، من قبل المطوّر)

مشان تشتغل أزرار «تسجيل الدخول بيوتيوب / فيسبوك / تويتش»، لازم تعمل تطبيق عند كل منصة. بعدها حط معرّفاته بـ GitHub:

**Settings ← Secrets and variables ← Actions ← New repository secret**

المفاتيح **ما بتنكتب بالكود أبداً**. الـ CI بيحطها بالبرنامج وقت البناء.

| السر (Secret) | من وين |
|---|---|
| `LS_GOOGLE_CLIENT_ID` | Google Cloud |
| `LS_GOOGLE_CLIENT_SECRET` | Google Cloud |
| `LS_TWITCH_CLIENT_ID` | Twitch Developers |
| `LS_FACEBOOK_APP_ID` | Meta for Developers |
| `LS_FACEBOOK_CLIENT_TOKEN` | Meta for Developers |

### يوتيوب (Google)

1. ادخل على <https://console.cloud.google.com/> واعمل مشروع جديد.
2. من **APIs & Services ← Library** فعّل **YouTube Data API v3**.
3. جهّز **OAuth consent screen**:
   - النوع External، واسم التطبيق live.studio.
   - ضيف الصلاحية `https://www.googleapis.com/auth/youtube`.
   - وهو بوضع Testing ضيف إيميلات المجرّبين (حتى 100).
4. من **Credentials ← Create credentials ← OAuth client ID** اختار النوع **Desktop app**. بيطلع Client ID و Client secret، وهدول بيروحوا عالـ Secrets.
5. مشان يقدر أي حد يستخدمه، اطلب **Verification** من Google، لأن صلاحية يوتيوب «حساسة».

> لازم يكون البث المباشر مفعّل بقناة المستخدم. أول مرة بياخد التفعيل حتى 24 ساعة.

### تويتش

1. ادخل على <https://dev.twitch.tv/console/apps> واضغط **Register Your Application**.
2. عبّي الحقول:
   - OAuth Redirect URL: `http://localhost`
   - Category: Broadcasting Suite
   - **Client Type: Public**
3. انسخ الـ Client ID وحطه بـ `LS_TWITCH_CLIENT_ID`.

### فيسبوك (Meta)

1. ادخل على <https://developers.facebook.com/apps> واعمل تطبيق جديد.
2. ضيف المنتج **Facebook Login**، وبإعداداته فعّل **Login from Devices**.
3. من **App settings ← Advanced** انسخ الـ **Client token**، ومن **Basic** انسخ الـ **App ID**.
4. الصلاحيات المطلوبة:
   - `publish_video`
   - `pages_show_list`
   - `pages_read_engagement`
   - `pages_manage_posts`

   بوضع Development بتشتغل بس لأصحاب أدوار بالتطبيق (Admin/Tester). لكل الناس لازم **App Review** من Meta.

### تيك توك، كيك، إنستغرام

هدول بيشتغلوا بعنوان خادم + مفتاح بث، بتحطهن مرة وحدة من **الإعدادات ← الحسابات**.

تسجيل الدخول المباشر لتيك توك بيحتاج موافقة شراكة من تيك توك.

## البناء على الكمبيوتر

### ويندوز

اتبع نفس خطوات `.github/workflows/build.yml`:

1. ابنِ libobs من مصدر OBS ‏30.2.3، بالـ preset `windows-x64`، وثبّته بمجلد.
2. ثبّت Qt 6.
3. نفّذ:

</div>

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 -DCMAKE_PREFIX_PATH="C:/obs;C:/obs/deps;C:/Qt/6.7.3/msvc2019_64" `
      -DLS_GOOGLE_CLIENT_ID=... -DLS_GOOGLE_CLIENT_SECRET=... -DLS_TWITCH_CLIENT_ID=... `
      -DLS_FACEBOOK_APP_ID=... -DLS_FACEBOOK_CLIENT_TOKEN=...
cmake --build build --config RelWithDebInfo
```

<div dir="rtl">

### نسخة ويندوز من لينكس (بدون ويندوز وبدون GitHub Actions)

```bash
tools/cross/build-windows.sh ~/win-build
```

بيبني libobs و live.studio لويندوز 64-بت بـ clang-cl، وبيطلّع ملف zip جاهز
(`live.studio-<version>-windows-x64.zip`). التفاصيل والمتطلبات بأول السكربت.

### لينكس (للتطوير)

</div>

```bash
sudo apt install libobs-dev obs-studio qt6-base-dev ninja-build cmake g++
cmake -S . -B build -G Ninja && cmake --build build && ./build/live-studio
```

---

## English summary

**live.studio** is a Windows live-streaming studio built on **libobs** (the OBS Studio engine), with an Arabic right-to-left gold UI.

### Features

- **Multistreaming:** one encoder per canvas feeds one RTMP output per destination, so all destinations go live at once.
- **Sign-in instead of stream keys:**
  - YouTube: OAuth loopback + PKCE. The app creates the broadcast through the YouTube Data API.
  - Twitch: device code flow.
  - Facebook: Login for Devices plus the Live Video API.
  - TikTok, Kick, Instagram and custom servers use a stream key.
- **Two canvases:**
  - a 16:9 main video;
  - a 9:16 `obs_view` with its own `video_t`.

  Each destination picks a canvas, and each scene keeps its own layout on each canvas.
- **OBS-style editing:**
  - scenes and sources, with a generic properties UI driven by `obs_properties`;
  - filters;
  - a vertical audio mixer (`obs_fader` / `obs_volmeter`);
  - transitions.
- **Other outputs:** recording, replay buffer and virtual camera.
- **Shortcuts:** hotkeys, plus `--record` / `--stream` command-line switches. The installer adds a **Ctrl+Alt+R** desktop shortcut that starts the app already recording. A second launch forwards its switches to the running instance.
- **Storage:**
  - Secrets (OAuth tokens, stream keys) are kept in Windows Credential Manager.
  - Settings go in `%LOCALAPPDATA%\live.studio`.

### OAuth setup

OAuth client IDs are injected at build time from GitHub Secrets. See the table above:

- `LS_GOOGLE_CLIENT_ID`
- `LS_GOOGLE_CLIENT_SECRET`
- `LS_TWITCH_CLIENT_ID`
- `LS_FACEBOOK_APP_ID`
- `LS_FACEBOOK_CLIENT_TOKEN`

Without them the app still builds. The sign-in buttons then explain that the keys are missing.

### Code layout

```
src/app        settings
src/auth       OAuth helpers, secure token storage
src/obs        libobs core (scenes, canvases, audio) and outputs (multistream, recording)
src/platforms  YouTube, Facebook, Twitch, stream-key platforms
src/ui         main window, preview, panels, dialogs, theme
installer      Inno Setup script
```

### License

GPL-2.0-or-later. It links libobs, which is GPL-2.0. The bundled Arabic fonts (Rubik, Readex Pro, Alexandria, Cairo, Tajawal, IBM Plex Sans Arabic, Almarai, Noto Kufi Arabic) are under the SIL Open Font License 1.1, see `resources/fonts/OFL.txt`.
