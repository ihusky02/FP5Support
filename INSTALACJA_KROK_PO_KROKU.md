# Instrukcja instalacji krok po kroku — FP5-SailfishOS-OpenSource-Addon

Ten pakiet zawiera otwartoźródłową warstwę usprawnień dla **Fairphone 5 z Sailfish OS 5**:
- **FP5-AppSupport** (akceleracja GPU Adreno 643L Turnip + ANGLE + 4-wątkowy blitter NEON, mostek obu aparatów, naprawa czujnika zbliżeniowego, mostki GPS, Bluetooth, powiadomień Lipstick, automatyczna synchronizacja ikon, audio 100% unity gain i zarządca energii CPU/MCE/Doze),
- obsługę sieci **Wi-Fi 6 (5 GHz) WPA3-SAE + PMF** dla ConnMan,
- natywną aplikację Sailfish OS Silica dla **Samsung Galaxy Buds3 Pro** (`harbour-galaxybuds`).

Paczka jest w 100% otwartoźródłowa — **nie zawiera** zamkniętych obrazów Sailfish OS, obrazów Waydroid/LineageOS ani plików Google (GApps). Oficjalne pakiety Waydroid pobierane są bezpośrednio z oryginalnych serwerów na urządzeniu użytkownika podczas instalacji.

---

## Krok 0: Wymagania wstępne

1. **Fairphone 5 z zainstalowanym bazowym portem Sailfish OS 5** (pobranym z oficjalnego kanału społecznościowego portu dla Fairphone 5).
2. Aktywne połączenie z internetem na telefonie (Wi-Fi lub dane komórkowe) — potrzebne do pobrania oficjalnych pakietów z repozytorium SailfishOS:Chum oraz czystego obrazu Androida z `ota.waydro.id`.
3. Włączony **Tryb deweloperski** na telefonie:
   - Otwórz **Ustawienia → Narzędzia programistyczne (Developer tools)**,
   - Włącz **Tryb deweloperski** oraz **Zdalne połączenie (Remote connection)**,
   - Ustaw hasło SSH (używane również przez `devel-su`).
4. Komputer z systemem Linux (zalecane, połączenie po kablu USB, domyślny adres telefonu `192.168.2.15`) **lub** instalacja bezpośrednio z Terminala na telefonie.

---

## Krok 1: Weryfikacja i rozpakowanie archiwum ZIP

Na komputerze sprawdź sumę kontrolną SHA-256 pobranej paczki i rozpakuj ją:

```bash
sha256sum -c FP5-SailfishOS-OpenSource-Addon-v1.0.zip.sha256
unzip FP5-SailfishOS-OpenSource-Addon-v1.0.zip
cd FP5-SailfishOS-OpenSource-Addon
chmod +x install.sh
```

---

## Krok 2: Uruchomienie instalatora

### Wariant A — Instalacja z komputera po USB (zalecana)

Podłącz Fairphone 5 kablem USB do komputera (wybierz tryb **Tryb deweloperski / Developer mode**) i uruchom:

```bash
./install.sh 192.168.2.15
```

*(Jeśli telefon ma inny adres IP, np. po Wi-Fi, podaj go zamiast `192.168.2.15`.)*

### Wariant B — Instalacja bezpośrednio na telefonie

Skopiuj plik `FP5-SailfishOS-OpenSource-Addon-v1.0.zip` do katalogu `Pobrane` (`~/Downloads`) na telefonie, otwórz **Terminal** w Sailfish OS i wykonaj:

```bash
cd ~/Downloads
python3 -m zipfile -e FP5-SailfishOS-OpenSource-Addon-v1.0.zip .
cd FP5-SailfishOS-OpenSource-Addon
chmod +x install.sh
devel-su ./install.sh --local
```

### Dodatkowe flagi instalatora (opcjonalne)
- `--no-galaxybuds` — pomija instalację natywnej aplikacji Galaxy Buds,
- `--skip-waydroid-init` — instaluje tylko narzędzia, poprawki GPU/kamer/Wi-Fi/czujnika bez ponownego pobierania obrazu Waydroid (przydatne przy aktualizacji istniejącej instalacji).

---

## Krok 3: Aktywacja Wi-Fi 6 (5 GHz) WPA3-SAE

Po zakończeniu instalatora uruchom ponownie telefon (zalecane) **albo** przeładuj ConnMan i kontener Androida w Terminalu:

```bash
devel-su systemctl restart connman
devel-su fp5-appsupport stop
devel-su fp5-appsupport start
```

Od tego momentu w standardowych **Ustawieniach → WLAN** możesz łączyć się zarówno z sieciami 2,4 GHz WPA2, jak i nowoczesnymi sieciami 5 GHz Wi-Fi 6 (WPA3-SAE + PMF).

---

## Krok 4: Instalacja aplikacji Android (do wyboru przez użytkownika)

Domyślnie instalator wgrywa całkowicie czysty, otwartoźródłowy obraz **Android 13 VANILLA** (bez usług Google).

### Opcja 1: Otwarte aplikacje (F-Droid / własne pliki APK)
Możesz zainstalować dowolny plik `.apk` jedną komendą (ikona pojawi się automatycznie w siatce aplikacji Sailfish OS):

```bash
fp5-appsupport install-apk /sciezka/do/aplikacji.apk
```
lub zainstalować sklep **F-Droid**:
```bash
fp5-appsupport install-browser fdroid
```

### Opcja 2: Opcjonalne Google Play Services (GApps) — pobierane samodzielnie
Paczka **nie zawiera** zamkniętych plików Google. Jeśli potrzebujesz Google Play Store, możesz samodzielnie przełączyć swój telefon na oficjalny obraz Waydroid GAPPS (pobierany bezpośrednio z serwerów projektu Waydroid):

```bash
devel-su fp5-appsupport init --gapps
devel-su fp5-appsupport grant-bridge
devel-su fp5-appsupport certify
```

1. Ostatnia komenda wyświetli Twój unikalny **Google GSF Device ID**.
2. Zarejestruj ten numer na stronie `https://www.google.com/android/uncertified/` (jednorazowa certyfikacja Play Protect).
3. Odczekaj kilka minut, zrestartuj kontener (`devel-su fp5-appsupport stop && devel-su fp5-appsupport start`) i otwórz **Google Play Store** z siatki aplikacji Sailfish OS.

---

## Krok 5: Weryfikacja działania

W Terminalu na telefonie wpisz:

```bash
devel-su fp5-appsupport status
```

Sprawdź, czy wszystkie poniższe usługi mają status `active`:
- `Mostek GPS (gpsd): active`
- `Mostek BT (btd): active`
- `Powiadomienia (notifd): active`
- `Energia/CPU (powerd): active`
- `Mostek kamery (camd): active`
- `Kontener Android: active`

Dodatkowe wskazówki:
- **Aparaty w aplikacjach Androida:** tylna i przednia kamera działają na żądanie (`Camera ID 110` i `111`). Natywna Kamera Sailfish OS działa normalnie, gdy żadna aplikacja Androida nie używa aparatu.
- **Galaxy Buds3 Pro:** sparuj słuchawki w **Ustawieniach → Bluetooth**, a następnie uruchom **Galaxy Buds** z siatki aplikacji.
- **Współdzielone pliki:** katalogi `Downloads`, `Pictures`, `Documents`, `Music`, `Videos` są automatycznie współdzielone dwukierunkowo między Sailfish OS a Androidem (`/sdcard`).
- **Cofnięcie poprawki `waydroid-sensord`:** oryginalny plik jest automatycznie zachowany jako `/usr/bin/waydroid-sensord.orig`.

---

## Informacje licencyjne i wyłączenie odpowiedzialności

- Cały autorski kod projektu objęty jest licencją **GNU GPL v3.0 lub nowszą** (plik `LICENSE`).
- Wykaz komponentów trzecich (w tym licencja MIT dla sterownika **Mesa 3D / Freedreno Turnip** `vulkan.adreno.so` oraz atrybucja protokołu **GalaxyBudsClient**) znajduje się w pliku `THIRD_PARTY_NOTICES.md`.
- Projekt ma charakter **nieoficjalny i społecznościowy** — nie jest powiązany z Fairphone, Jolla, Google, Qualcomm, Samsung, Waydroid ani LineageOS.
- Oprogramowanie dostarczane jest w stanie **„TAK JAK JEST” (AS-IS)** bez gwarancji; instalację wykonujesz na własną odpowiedzialność.
