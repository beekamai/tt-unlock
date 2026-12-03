# TT-UNLOCK

<p align="center">
  <b>TikTok region unlock</b> — static Windows tool (adb + pure C++ DEX rewrite)<br/>
  Regions: <b>Germany (DE), United States (US), United Kingdom (GB)</b>
</p>

<p align="center">
  🇬🇧 <a href="#english">English</a> · 🇷🇺 <a href="#русский">Русский</a>
</p>

<p align="center">
  <img alt="platform" src="https://img.shields.io/badge/platform-Windows%20x64-blue">
  <img alt="lang" src="https://img.shields.io/badge/C%2B%2B-17-orange">
  <img alt="version" src="https://img.shields.io/badge/version-0.5.0-informational">
  <img alt="license" src="https://img.shields.io/badge/license-MIT-green">
</p>

---

## English

### What it does

On devices with a **RU SIM** (MCC 250), the TikTok Android client often reports `carrier_region=ru` from `TelephonyManager` even when traffic exits via a non-RU VPN. That signal is enough for a restricted / frozen feed.

**TT-UNLOCK** (stock TikTok only — no third-party mod APKs):

1. Pulls the installed split APKs over **adb**.
2. Applies the selected region to the matching SIM country wrappers and TikTok region getters. The original build tested is **48.0.4 (2024800040)**.
3. Uses the selected operator code or name when that exact string exists in the same DEX. Build 48.0.4 exposes the country strings at the patch sites, so its patch changes the ISO and region getters.
4. Signs and verifies every split, then offers to save the complete set or install it.

### Requirements (any PC)

| Need | Notes |
|------|--------|
| Windows 10/11 **x64** | prebuilt static `.exe` needs no MinGW DLLs |
| USB debugging enabled | accept the RSA prompt on the phone |
| Internet on first run | only if the toolchain below is missing |

**The toolchain installs itself.** On a fresh machine with no Android SDK and no
Java, the tool offers to fetch what it needs (~110 MB total) and unpacks it into
`%LOCALAPPDATA%\tt-unlock\sdk`:

| Component | Source | Size |
|-----------|--------|------|
| platform-tools (`adb`) | `dl.google.com` | ~8 MB |
| build-tools (`apksigner`, `zipalign`) | `dl.google.com` | ~56 MB |
| Java 21 JRE (`java`, `keytool`) | Adoptium API | ~47 MB |

No admin rights, no installer, no `PATH` changes. An SDK or JDK already on the
machine is detected first and reused, so nothing is downloaded twice. To undo
everything, delete that one folder.

Optional for building from source: MSYS2 MinGW64 (`g++` / `gcc`).

### Quick start (release binary)

**On the phone, once:**

1. Install the **original** TikTok from Play. Open it and use the features you need so Play can deliver any required dynamic modules.
2. Settings → About phone → tap **Build number** 7 times (Xiaomi: *HyperOS/MIUI version*).
3. Settings → Developer options → enable **both**:
   - **USB debugging**
   - **Install via USB** ← installs fail without it
   On Xiaomi this second toggle needs a Mi account, a SIM and internet, otherwise it flips back.
4. Plug in the cable, set USB mode to **File transfer**, accept *Allow USB debugging* (tick *Always*).
5. If you use a VPN, select an exit in the region you chose for the patch.

**On the PC:**

```text
tt-unlock.exe
```

Choose **[1] Пропатчить TikTok** in the Russian menu and select a region. The tool saves the signed APK set in a new subfolder of `output/`. Install only after reviewing the prompt. Replacing the Play build clears local data, including drafts and the current login. On phones that show an installation prompt, confirm it on-screen.

The first run creates `tt-unlock.jks` next to the executable. To change the region, start from the original Play build again.

### If install fails

The tool prints adb's error and attempts to reinstall the original APK set it pulled. Reinstalling the APKs does not restore app data.

| adb says | Fix |
|----------|-----|
| `INSTALL_FAILED_USER_RESTRICTED` | enable **Install via USB** in Developer options |
| `INSTALL_FAILED_ABORTED` | the *Install app?* dialog on the phone was not confirmed |
| `INSTALL_FAILED_VERIFICATION_FAILURE` | Android rejected APK verification |
| `INSTALL_FAILED_MISSING_SPLIT` | TikTok was incomplete — reinstall from Play, use it, patch again |
| `INSTALL_FAILED_UPDATE_INCOMPATIBLE` | another TikTok with a different signature is still on the device (work profile / second user) |
| `INSTALL_FAILED_INSUFFICIENT_STORAGE` | free up ~1 GB |

### Important

- The tool patches the installed set of modules. Google Play delivers dynamic modules to the original build.
- Play updates restore stock code; re-run the tool after updates.
- Server-side `device_id` / account history can still limit some surfaces (e.g. search) even with a clean SIM spoof.
- Modified client → ban / policy risk. Educational tooling; you are responsible for use.
- This repo does **not** redistribute TikTok APKs.

### Build from source

```powershell
# MinGW g++ on PATH, or MSYS2 mingw64
.\build.ps1
# → build\tt-unlock.exe  and  release\tt-unlock.exe
```

```bash
make release
```

### Layout

```text
tt-unlock/
  release/tt-unlock.exe   # static prebuild
  src/
    main.cpp              # menu, pipeline, tool detection
    dex_patch.hpp         # SIM country and region getters
    adb.hpp  apk.hpp      # device I/O, apk repack
    bootstrap.hpp         # auto-install of adb / build-tools / JRE
    netfetch.hpp          # WinHTTP download
    unzip.hpp             # miniz extraction (zip-slip safe)
    ui.hpp  util.hpp  process.hpp
  third_party/miniz/      # zip + deflate
  build.ps1  Makefile
  README.md  LICENSE
```

---

## Русский

### Зачем

С **российской SIM** (MCC 250) клиент TikTok часто шлёт `carrier_region=ru` из `TelephonyManager`, даже через VPN. Лента в приложении может оставаться «замороженной», хотя веб на том же IP уже нормальный.

### Что делает

1. Снимает установленные split-APK через `adb`.
2. Применяет выбранный регион к методам определения страны SIM и региона TikTok. Проверенная сборка оригинала — **48.0.4 (2024800040)**.
3. Меняет код и имя оператора при наличии точного значения в том же DEX. В 48.0.4 для мест патча доступны ISO страны SIM и код региона.
4. Подписывает и проверяет каждый APK. Затем предлагает сохранить комплект или установить патч.

### Нужно на любом ПК

- Windows 10/11 x64  
- USB-отладка  
- интернет при первом запуске — только если чего-то из тулчейна нет  

**Тулчейн ставится сам.** На чистой машине без Android SDK и Java тул предложит
скачать недостающее (~110 MB) и распакует в `%LOCALAPPDATA%\tt-unlock\sdk`:

| Компонент | Откуда | Размер |
|-----------|--------|--------|
| platform-tools (`adb`) | `dl.google.com` | ~8 MB |
| build-tools (`apksigner`, `zipalign`) | `dl.google.com` | ~56 MB |
| Java 21 JRE (`java`, `keytool`) | Adoptium API | ~47 MB |

Без прав администратора, без инсталлятора, `PATH` не трогается. Уже стоящие в
системе SDK/JDK находятся первыми и переиспользуются — второй раз ничего не
качается. Чтобы откатить всё — удалить эту папку.

### Запуск

**На телефоне, один раз:**

1. Поставь **оригинальный** TikTok из Play Маркета и открой нужные функции, чтобы Play докачал их модули.
2. Настройки → О телефоне → 7 раз по **«Номер сборки»** (Xiaomi — по *«Версия HyperOS/MIUI»*).
3. Настройки → Для разработчиков → включи **оба** пункта:
   - **Отладка по USB**
   - **Установка через USB** ← без неё установка упадёт
   На Xiaomi второй тумблер требует Mi-аккаунт, SIM и интернет, иначе отскакивает.
4. Подключи кабель, режим USB — **«Передача файлов»**, подтверди *«Разрешить отладку»* (галочка *«Всегда»*).
5. Если пользуешься VPN, выбери выход в регионе патча.

**На ПК:**

```text
tt-unlock.exe
```

В меню выбери **[1] Пропатчить TikTok** и регион. Утилита сохранит комплект подписанных APK в новой подпапке `output/` и предложит установить его. При замене оригинала сбрасываются вход, настройки и локальные черновики. Если телефон покажет запрос на установку, подтверди его на экране.

При первом запуске утилита создаёт ключ `tt-unlock.jks` рядом с `exe`. Чтобы сменить регион, снова начни с оригинальной сборки из Play.

### Если установка упала

Утилита покажет ошибку adb и попробует вернуть исходный комплект APK. Переустановка APK не восстанавливает данные приложения.

| adb пишет | Что делать |
|-----------|------------|
| `INSTALL_FAILED_USER_RESTRICTED` | включить **«Установка через USB»** в меню «Для разработчиков» |
| `INSTALL_FAILED_ABORTED` | на телефоне не подтвердили окно *«Установить приложение?»* |
| `INSTALL_FAILED_VERIFICATION_FAILURE` | Android отклонил проверку APK |
| `INSTALL_FAILED_MISSING_SPLIT` | TikTok был неполный — переставить из Play, попользоваться, патчить снова |
| `INSTALL_FAILED_UPDATE_INCOMPATIBLE` | на устройстве остался TikTok с другой подписью (рабочий профиль / вторая учётка) |
| `INSTALL_FAILED_INSUFFICIENT_STORAGE` | освободить ~1 GB |

### Важно

- После обновления TikTok из Play — патч слетает, гоняй тул снова.  
- Серверный `device_id` / история аккаунта могут резать отдельные экраны (поиск) даже при живой ленте.  
- Мод-клиент = риск бана. Educational tooling.  
- В репо **нет** APK TikTok.

### Сборка

```powershell
.\build.ps1
```

---

## License

MIT — see [LICENSE](LICENSE).
