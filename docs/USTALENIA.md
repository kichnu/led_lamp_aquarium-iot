# RL90 — ustalone i do ustalenia przed kodowaniem

Stan na 2026-10-10. Etap 1 zaimplementowany w `src/` (build OK), nietestowany na sprzęcie. Etap 2 (ESP-NOW) zaimplementowany 2026-10-10, działa na obu lampach (wykrywanie, „ustaw na wszystkich”, kasowanie). Zbiorczy przegląd; szczegóły i uzasadnienia w `RL90_HANDOFF.md` (sekcje w nawiasach)
i `CURVE_EDITOR_IMPLEMENTATION.md`.

---

## Ustalone

### Sprzęt / platforma
- Seeed XIAO ESP32-C3. A–D i FAN sterowane bezpośrednio z GPIO przez 1 kΩ, bez buforów. FAN ma 3,3 V, 2N7002
  niepotrzebny (§3, §4 #1).
- Wersja czarna lampy (2026-10-09): pull-down na pinie 2 Hi7001 (C 500 Ω, A/B/D 1 kΩ) → linia wisząca = OFF,
  brak błysku przy starcie/resecie. A–D z ESP bez rezystora szeregowego (z 1 kΩ kanał C by się nie zapalał), FAN
  przez 1 kΩ. Polaryzacja bez zmian — jeden firmware dla obu lamp, bez `#if` (§3.1).
- Pinout (§11): PWM A–D = GPIO3–6 (przetestowane), ~~FAN = GPIO7~~ → GPIO7 = pin roli master/slave (2026-12-12),
  I2C SDA 21 / SCL 20, DS18B20 (rezerwa, nieużywana) = GPIO2, przycisk provisioning = GPIO10, GPIO8/9 wolne.
- FRAM I2C 32 KB (FM24W256 / MB85RC256V) pod 0x50–0x53 (nie 0x57), DS3231 0x68 na tej samej magistrali (§10).
- PWM LED: LEDC 14 bit, 100 % = 2^14, **500 Hz** jako `#define LED_PWM_FREQ_HZ 500` (stała kompilacji, nie w FRAM)
  (§6).
- ~~Wentylator: PWM **500 Hz** (`#define FAN_PWM_FREQ_HZ 500`), PWM wentylatora = szacowana moc LED (P 45 % → 45 %),
  histereza: start przy P ≥ 20 %, stop przy P < 18 % (`fan_min_pct` = 20, `fan_off_pct` = 18, w FRAM).~~
  → 2026-12-12: chłodzenie pasywne na radiatorze, wentylator i jego logika do usunięcia (patrz „Master/slave”).
- Udział mocy kanałów (`power_frac`, domyślne w FRAM do czasu pomiaru #4–#5): A 15 %, B 10 %, C 60 %, D 15 %.
  Nie są addytywne: część diod świeci w dwóch kanałach naraz, więc Σ mocy kanałów mierzonych osobno > moc przy
  wszystkich włączonych. Edycja w GUI w sekcji „settings” (domyślnie ukrytej).
- Zasilanie 5 V z 24 V przez moduł step-down (OKI-78SR / R-78B), nie liniowo (§12).
- Start bez pull-downów na A–D: przy włączeniu zasilania / resecie ~1 s błysku 100 %, jak oryginalny sterownik
  (§3, §6). Po włączeniu zasilania rampa od 0 do wartości programu.

### Architektura
- ~~Lampa autonomiczna (własny RTC + FRAM, krzywa liczona lokalnie). ESP-NOW między lampami, bez mastera,
  każda lampa serwuje GUI (§9.1).~~ → od 2026-12-12 master/slave przez ESP-NOW (sekcja „Master/slave”).
- Odrzucone (2026-11-16): jeden wspólny sterownik poza lampami (2 m przewodu: 24 V/GND + A–D + FAN) zamiast ESP
  w każdej lampie. Nie wracać do tego. Powody: jeden punkt awarii dla całego oświetlenia, biała lampa przy
  odłączonym kablu świeci na 100 %, potrzebny bufor dla każdej lampy (74ACT) i staranne prowadzenie mas/ekranowanie.
  Ponownie odrzucone 2026-12-12 w wariancie z 30 cm przewodów od środkowej lampy: przewody między lampami widoczne,
  do tego bufory (C3 ma 6 kanałów LEDC na 12 sygnałów) i lutowanie. Zamiast tego master/slave przez ESP-NOW.
  2026-12-13: wariant z buforem przy każdej lampie wraca jako opcja — sekcja „Opcja: jeden ESP + bufory”.
- Stały IP + własna ścieżka nginx `/device/lampN/`, trusted-proxy jak w termostacie.
- Czas: RTC w UTC, krzywe w czasie lokalnym (`POLAND_TZ`), program przeskakuje z zegarem przy DST (§9.2).
- OTA + log-socket od pierwszego etapu; reuse modułów z `src/` (RTC, web, provisioning, credentials, security).
- Etapy: szkielet (OTA, provisioning, RTC, FRAM I2C, PWM z harmonogramem) → ESP-NOW + biblioteka programów.

### Restart dobowy (§15)
- Zostaje (dane z dozownika na tym samym C3 i stosie web: wyciek ~36 KB/dobę po poprawkach).
- Okno ok. 00:00–01:00, flaga dnia w FRAM przeciw pętli restartów, warunki: brak trybu testowego/nocnego, brak
  rampy, wszystkie kanały programu = 0.
- Bez nocnego błysku: A–D LOW + `gpio_hold_en` przed `ESP.restart()`, zwolnienie po inicjalizacji LEDC.
  Bez osobnego testu w `pwm_test/` — weryfikacja na finalnym sprzęcie i kodzie (OTA jest przed finalną
  implementacją, obudowy nie trzeba otwierać). Jeśli hold nie zadziała: nocny błysk do czasu poprawki przez OTA
  jest akceptowalny (lampa to nie dozownik).
- Po restarcie planowym od razu wartość programu, bez rampy.
- Free heap + największy blok w logach i `/api/status`; po kilku tygodniach ocena, czy restart jest potrzebny.

### FRAM (2026-09-23) — szczegóły w `FRAM_MAP.md`
- 8 KB obszaru systemowego (0x0000–0x1FFF) + **24 sloty programów** × 1 KB (0x2000–0x7FFF).
- Wzorce: nagłówek 32 B + poświadczenia na 0x0020 (dozownik), stałe sloty z rezerwą (termostat), magic + CRC w
  każdym structcie, lazy-init per sekcja, `static_assert`, `#pragma pack(1)`.
- Wersja layoutu dotyczy tylko obszaru systemowego — zmiana configu nigdy nie kasuje programów ani poświadczeń.
- Brak osobnego katalogu: katalogiem są nagłówki slotów. Tombstone: ring 126 id.
- Nagłówek programu 64 B z `created_ts` i `parent_id`; `magic` zapisywany ostatni, kasowanie = `magic = 0`.
- Programu fabrycznego nie da się skasować (2026-09-26): GUI bez ✕, backend zwraca 409, jego id nigdy nie trafia
  do TOMBSTONES. Przy starcie, jeśli brak go w bibliotece (pusta FRAM albo skasowany przez starszy firmware),
  jest instalowany ponownie; jako aktywny ustawiany tylko przy pustej FRAM.

### Watchdog (2026-09-23)
- Domyślne zostają: Interrupt WDT 300 ms, Task WDT 5 s z resetem (sdkconfig C3 frameworku).
- `enableLoopWDT()` w `setup()` — podpina `loop()` pod TWDT (domyślnie Arduino go nie pilnuje, więc zawieszenie
  z oddawaniem CPU, np. pętla retry I2C z `delay()`, zostawiłoby PWM na ostatniej wartości bez resetu).
- `esp_task_wdt_reset()` w `ArduinoOTA.onProgress()` — sprawdzony fix z dozownika
  (`OTA_WIFI_UPLOAD_PATTERN.md`), zachować przy przenoszeniu wzorca z termostatu.
- Timeout 5 s bez zmian; wywołania blokujące `loop()` dłużej poprawiać, nie wydłużać timeoutu. Przy przenoszeniu
  modułów z `src/` przejrzeć: sync NTP (`rtc_controller`), łączenie Wi-Fi, zapis FRAM.
- `esp_reset_reason()` w `/api/status` i logu + licznik resetów WDT/panic w FRAM.
- Reset z watchdoga = błysk 100 % (bez `gpio_hold`), akceptowany jako sytuacja awaryjna.

### Edytor i program
- Krzywa łamana (interpolacja liniowa), bez Akimy i RDP; punkty nigdy nie są kasowane automatycznie.
  Max 48 punktów/kanał, `MERGE_MIN` = 1 min — walidacja API tak samo: t całkowite, ściśle rosnące (różnica ≥ 1 min).
- UI wg `curve_editor_linear.html`: krzyż ▲▲/▲/＋✕/▼/▼▼, przesuw krzywej ±10 min, widok 08:00–24:00
  (tylko GUI — dane obejmują całą dobę 0–1440).
- Format w FRAM: punkt = `uint16 t` + `uint16 v` (setne %), slot 1 KB, nagłówek zapisywany jako ostatni.
- Programy niezmienne: „zapisz” zawsze tworzy nowy program (nowe id 64 bit), „skasuj” zostawia tombstone.
  Zmiana nazwy (✎ na liście, 2026-09-26) = kopia pod nowym id (`parent_id` = stare), przełączenie aktywnego
  bez rampy, skasowanie starego (tombstone) — dane dalej niezmienne, ESP-NOW bez dodatkowych reguł; wymaga
  wolnego slotu, fabrycznego nie dotyczy.
  Edytor bez pola nazwy (2026-09-26): nowy program dostaje „Program NNNN” z licznika `programs_created`
  (SYSTEM_STATE, uint32, tylko rośnie; nazwa = (n−1) mod 9999 + 1, 4 cyfry). Numer także w nagłówku programu
  (`seq`), przy starcie licznik ≥ max `seq` ze slotów (odporność na reinicjalizację obszaru systemowego). GUI
  pokazuje „N created”. ESP-NOW: przy synchronizacji lampa bierze max(własny, cudzy) licznik.
  Limit 24 programów, first-fit slot, numer slotu niewidoczny w GUI.
  Program fabryczny ze stałym id `0x524C393046414354` (ASCII „RL90FACT”) zaszytym w firmware. Punkty (t w min,
  v w setnych %; zaokrąglone do pełnych godzin i dziesiątek %):
  ```
  A: [0,0] [600,0] [660,4000]  [1260,4000]  [1320,0] [1440,0]   10:00–11:00 rampa, 11:00–21:00 40 %, 22:00 zero
  B: [0,0] [600,0] [660,7000]  [1260,7000]  [1320,0] [1440,0]   70 %
  C: [0,0] [600,0] [660,10000] [1260,10000] [1320,0] [1440,0]   100 %
  D: [0,0] [600,0] [660,9000]  [1260,9000]  [1320,0] [1440,0]   90 %
  ```
- Karta Programs (2026-09-26): jedna karta, wykres + karetka zawsze na górze. Pod nimi strefa o stałej wysokości
  (= klawiatura z przyciskami): lista programów (podgląd) albo klawiatura + 0.1% / 08–24 / Save / Close (edycja),
  przełączane Edit ↔ Save/Close. Podgląd: klik w wiersz podmienia wykres (wszystkie kanały, tylko karetka), start
  = program aktywny; oglądany = niebieski obrys, aktywny = zielony. Close z niezapisanymi zmianami pyta
  „Discard changes?”. Lista dłuższa niż strefa przewija się.
- Lista programów w GUI alfabetycznie (bez rozróżniania wielkości liter, `localeCompare(…, 'pl')`).
- v w programie = % mocy kanału (liniowo z duty), nie % „postrzegany”. Wykres ma obrazować moc traconą w kanałach
  (≈ PAR przy równej sprawności LED). γ nie służy już percepcji — zostaje (domyślnie 1) tylko jako ewentualna korekta
  nieliniowości drivera, razem z `min_duty`.
- Oś Y wykresu: każdy kanał 0–100 % własnej mocy (jak w prototypie). Osobno w GUI wyświetlana szacowana moc tracona
  na LED (Σ `power_frac` · duty) — ta sama wartość, której używa wentylator.
- PWM: `duty = max(min_duty, pow(v, gamma) · 16384)`, parametry per kanał w FRAM (do pomiaru: γ = 1, min_duty = 0).
- ~~Wentylator feedforward, bez czujnika: `P = Σ power_frac · duty` (duty po gammie/`min_duty`), przeliczane co ~30 s
  i wprost na PWM = min(P, 100 %) (Σ może przekroczyć 1). Histereza: wyłączony → start przy P ≥ 20 %,
  włączony → stop przy P < 18 %. Bez kick-startu.~~ → wentylator usunięty (2026-12-12).
- Tryb testowy: start od 50 %, bez timeoutu. Tryb nocny: preset z FRAM, tylko ręcznie. Jedna wspólna rampa dla
  przełączeń trybów i programów. ~~domyślnie 10 s, zakres 3–30 s w GUI (`ramp_s` w FRAM)~~ → od 2026-10-10 stała
  5 s w kodzie (`RAMP_MS`), bez ustawienia w GUI (patrz „Synchronizacja trybów”).
- GUI trybów (2026-09-26): przełącznik Auto Mode / Service Mode (wzorzec z dolewki) w karcie statusu; Service Mode
  to stan samego GUI — odblokowuje Night Light / Test Light, lampa dalej jedzie programem do wyboru jednego z nich;
  powrót do Auto = `manual-exit`. Test Light: słupki kanałów w karcie statusu stają się suwakami (kreska = wartość
  zadana, krok 1 %, wypełnienie = faktyczne wyjście). Night Light tylko włącza preset; preset edytowany w Settings
  (pola A–D w %, zapis przy włączonym Night Light od razu zmienia wyjście). Osobna karta Manual Control usunięta.
- API: POST jako form-urlencoded (szkic w `CURVE_EDITOR_IMPLEMENTATION.md` §6).

### Master/slave (2026-12-12, do implementacji)
Powód: problem z wentylatorami → chłodzenie pasywne na dużym radiatorze, przy okazji uproszczenie synchronizacji.
- Zawsze jeden program dla wszystkich trzech lamp.
- Master: lampa z FRAM i RTC (DS3231). Jedyne źródło prawdy: biblioteka programów, aktywny program, tryb
  (Night/Test/Auto), ustawienia; pełne GUI z edytorem.
- Slave: samo ESP, bez FRAM i RTC. Replika, nie strumień: slave liczy krzywą lokalnie (`light_engine`) z kopii
  aktywnego programu w NVS; zanik ESP-NOW lub awaria mastera nie zatrzymuje świecenia. Heartbeat mastera niesie
  czas UTC, id aktywnego programu, tryb i wartości Test Light; inne id → slave pobiera program (transfer w kawałkach
  jak dziś), zapisuje w NVS i przełącza rampą. Czas po restarcie bez mastera: SNTP; bez żadnego źródła czasu →
  rampa do 0 i badge „brak czasu”. GUI slave'a tylko statusowe (stan, rola, link do mastera, wersja), bez edytora.
- Rola z pinu GPIO7 (dawny FAN; nie strapping): `INPUT_PULLUP`, odczyt raz przy starcie; zworka do GND = master,
  wiszący = slave. Przewód FAN do lampy odłączyć (wejście wentylatora ma 3,3 V → pin zawsze HIGH). Jedna binarka
  dla wszystkich lamp, bez `#if`. Rola nigdy z wykrycia FRAM: master bez FRAM/RTC = badge błędu, nie cichy slave.
  Rola w GUI i w `/api/status` (`role`); heartbeat niesie rolę, dwa mastery = badge „konflikt”.
- Provisioning slave'a (etap 1): jak dziś przez AP (GPIO10 5 s), poświadczenia zaszyfrowane w NVS zamiast FRAM.
  Klucz grupy ESP-NOW nadal z hasła Wi-Fi. Formularz AP ten sam co w masterze; w nagłówku strony AP wyświetlana
  rola („RL90 master” / „RL90 slave”) — od razu widać, czy zworka GPIO7 jest dobrze ustawiona.
- Ustawienia (gamma i `min_duty` kanałów, preset nocny, `power_frac`) wspólne dla wszystkich lamp, trzymane
  w FRAM mastera i rozsyłane do slave'ów; ewentualne różnice między lampami bez znaczenia.
- Git: tag `espnow-p2p-final` na ostatnim stanie architektury bez mastera, praca na gałęzi `master-slave`,
  scalenie do `main` po teście na sprzęcie. Bez osobnego repo.
- Pomiar temperatury: nie implementujemy (DS18B20 na GPIO2 zostaje tylko jako rezerwa pinu).
- Odpada z obecnego ESP-NOW: wymiana i scalanie katalogów, kolejka pobierania, „last command wins” z kluczem
  sesji, wzajemne ustawianie czasu, blokowanie grupy przy błędzie FRAM. Panel dotykowy (home_display-iot,
  `CtrlHbBody`) rozmawia tylko z masterem — sprawdzić przy przeróbce.
- Bez zmian: biała lampa przy martwym ESP świeci 100 % (brak pull-downów) — przy chłodzeniu pasywnym potwierdzić,
  że radiator wytrzymuje 100 % na stałe, albo dołożyć pull-downy jak w czarnej.

### Opcja: jeden ESP + bufory CD74HC4050E (2026-12-13, niewybrana, nietestowana)
Alternatywa dla master/slave przez ESP-NOW (sekcja wyżej pozostaje planem). Jeden ESP w lampie „master” steruje jej
driverami bezpośrednio, do dwóch pozostałych lamp idzie po 30 cm przewodu (A–D + GND), bufor dopiero przy lampie.
Wystarczą 4 sygnały PWM, bo program i ustawienia są wspólne.
- Bufor: CD74HC4050E (DIP-16, 6 buforów nieodwracających), 1 szt. na lampę, zasilany z 3,3 V jej AMS1117 (zasilał
  tylko moduł CBU). Wejścia bez diody do VCC — lampa bez zasilania nie obciąża linii.
- Piny (wejście → wyjście): A 3 → 2, B 5 → 4, C 7+9 → 6+10 (dwa bufory równolegle), D 11 → 12; 14 do GND, 15 wolny;
  **VCC = pin 1**, GND = pin 8, 13 i 16 niepodłączone; 100 nF między 1 i 8.
- Przy ESP 100 Ω szeregowo na każdą gałąź kabla; przy buforze 4,7 kΩ do GND na każdym sygnale (przerwany kabel albo
  ESP w resecie = lampa ciemna, także biała); wyjścia na pady A–D bez 1 kΩ.
- Master najlepiej czarna lampa (własne pull-downy) — wtedy przy martwym ESP wszystkie trzy są ciemne.
- Zasilanie: trzy zasilacze, każdy z własną parą +/− do swojej lampy; masy łączy tylko kabel sygnałowy, nie łączyć ich
  drugi raz przy zasilaczach. Sprawdzić omomierzem, czy radiator nie tworzy drugiego połączenia mas.
- Koszt: jeden punkt awarii (ESP, przetwornica albo zasilacz mastera gasi wszystkie lampy), brak informacji zwrotnej
  z pozostałych lamp. Zysk: odpadają dwa ESP, synchronizacja i provisioning slave'ów; ESP-NOW tylko dla panelu.
- Zamienniki: SN74AHC125N (DIP-14, OE do GND; 4 mA na wyjście, kanał C czarnej lampy bierze ok. 5,5 mA),
  SN74LVC245A (3,3 V; DIP-20 trudno dostępny, SSOP-20 na adapterze). Nie stosować: CD4050BE (za słaby przy 3,3 V),
  74HCT4050 / 74AHCT125 (ok. 5 V), 74HC4049 (odwraca), 74LVCH/LVTH245 (bus-hold), moduły BSS138 / TXS0108E.
- Test przed decyzją: jedna lampa z buforem na obecnym firmware — kanały przy 1 / 50 / 100 %, odłączenie kabla w trakcie
  świecenia.

### ESP-NOW (2026-10-10) — plan w `ESPNOW_PLAN.md`
- Klucz grupy do HMAC ramek wyliczany z hasła Wi-Fi (SHA-256 ze stałą), provisioning bez zmian. Zmiana hasła
  Wi-Fi = ponowny provisioning obu lamp (i tak konieczny).
- Jeden punkt dostępowy — kanał ESP-NOW = kanał połączenia Wi-Fi, bez przypinania BSSID / stałego kanału.
- „Ustaw na wszystkich” działa od razu: każda lampa (po pobraniu brakującego programu) przełącza się zwykłą
  rampą, bez potwierdzania na pozostałych lampach.

### Synchronizacja trybów (2026-10-10, zaimplementowane 2026-10-11, nietestowane na sprzęcie)
Cel: z dashboardu VPS jednej lampy obsługiwać wszystkie.
- Synchronizowane jest przełączanie trybów: Night Light, Test Light i powrót do Auto — zawsze na wszystkich
  lampach online, bez wyboru „This lamp / All lamps”.
- Settings zostają lokalne dla każdej lampy: sekcje „Lamp”, „Night Light preset”, „Channels”. Night Light na
  każdej lampie włącza jej własny preset.
- Test Light synchronizowany na żywo: suwaki na jednej lampie ustawiają te same wartości (% mocy kanału) na
  wszystkich. Wartości pośrednie bez ACK, ostatnia (puszczenie suwaka) z ACK i ponawianiem, numer sekwencji
  w sesji testu przeciw spóźnionym powtórkom.
- Rampa: ustawienie `ramp_s` usuwane z Settings, stała w kodzie 5 s (wspólna dla przełączeń trybów i programów
  — przejścia grupowe trwają tyle samo na każdej lampie). Pole `ramp_s` w LAMP_CONFIG zostaje nieużywane
  (bez zmiany layoutu FRAM).
- Wartości ręczne (Test Light) nakładane od razu po żądaniu HTTP / ramce ESP-NOW, bez czekania na tick silnika
  światła 100 ms — różnica między lampami ~5–15 ms zamiast do ~110 ms.
- Rozjazd trybów (np. lampa była offline przy poleceniu) widoczny w karcie Lamps; wyrównanie ręcznym przyciskiem
  jak „Apply active program to all lamps”, bez automatycznego wchodzenia w Night po powrocie lampy.
- Ustalone 2026-10-11:
  - wejście w Test Light z lampy A: pozostałe lampy dostają wartości A (start 50 %, czyli to samo co lokalnie);
  - kolizja poleceń z różnych lamp: wygrywa ostatnie. Sesja trybu = (zegar, MAC lampy, która ją zaczęła);
    zegar = max(UTC, najwyższy widziany + 1), remis rozstrzyga MAC — ta sama kolejność na każdej lampie.
    Nowa sesja unieważnia spóźnione ramki suwaków starej; ruszenie suwaka na lampie B w sesji zaczętej na A
    otwiera nową sesję B;
  - tryb nie przeżywa restartu/zaniku zasilania — lampa wraca w Auto, rozjazd widać w karcie Lamps;
  - GUI lampy B po zmianie trybu z innej lampy sam przełącza przyciski Auto/Night/Test i suwaki
    (z `/api/status`).
- Implementacja: ramki `FT_MODE` (pełny stan: tryb + wartości Test Light, `seq` w sesji) i `FT_MODE_ACK`.
  Przełączenie trybu i puszczenie suwaka: unicast do każdej lampy online, ponawianie co 250 ms do 8 razy;
  wartości w trakcie przeciągania: jeden broadcast bez ACK, GUI wysyła najwyżej co 100 ms. Ramki wysyłane od
  razu z handlera HTTP (nie w następnym obiegu `loop()`). `POST /api/mode-all` + przycisk „Apply mode to all
  lamps” (gdy któraś lampa online ma inny tryb). `manual-set` z `mode=test` = suwak (synchronizowany, 409 gdy
  lampa nie jest już w Test Light); bez `mode` = preset nocny z Settings, tylko lokalnie. Heartbeat niesie
  zegar bieżącej sesji (`mode_clock`, na końcu ramki — starszy firmware jest akceptowany) i jego zmiana trybu
  wysyła heartbeat od razu.
  - Konsekwencja: lampa, która wróciła online, nie wchodzi w Night/Test sama, ale dołączy do Test Light,
    gdy ktoś ruszy suwakiem (ramka broadcast niesie pełny stan i nowszą sesję).

### Sekrety i awaria FRAM/RTC (2026-10-29)
Reguły globalne: `~/.claude/CLAUDE.md` („Sekrety w kodzie”, „Krytyczne bloki sprzętowe”), stan zgodności w
`~/dev-knowledge/iot-security/secrets-in-firmware.md` i `~/dev-knowledge/esp32/critical-hardware-alarm.md`.

Przyczyna: lampa .6 wystartowała bez FRAM (badge „RAM ONLY”, restart nie pomógł). Log USB: `FRAM not found at
0x50!` także po odzyskiwaniu magistrali; odczyt DS3231 przy starcie OK, ale zapis czasu (`rtc.adjust()` z NTP /
od peera) kończy się NACK. Usterka sprzętowa (podejrzenie: zasilanie/masa FRAM, niezasilony układ obciąża I2C) —
do pomiaru na lampie. Znaleziono: zimny lut na GND FRAM oraz rezystory 4,7 kΩ na SDA/SCL podłączone do GND
zamiast do 3V3 (pull-down zamiast pull-up wg HANDOFF §11). Naprawione 2026-10-29 (lut + pull-upy na 3V3), lampa działa. Do sprawdzenia
pull-upy w lampie .5. Program
fabryczny z RAM, Wi-Fi z hardkodowanego fallbacku, więc lampa wyglądała na sprawną. ESP-NOW odrzucał każdy
program („FRAM error”, `importProgramBlob()` → `!isFramInitialized()`), a „ustaw na wszystkich” wywołane z .6
przestawiło .5 na program fabryczny.

- **Hasło Wi-Fi w repo:** prawdziwe SSID/hasło było w `src/config/config.cpp` (fallback `credentials_manager`),
  repo publiczne — usunięte z kodu 2026-10-29 (zostaje w historii git). Rotację hasła i ponowny provisioning obu lamp robi Krzysztof.
  Po rotacji ESP-NOW (HMAC z hasła Wi-Fi) działa dopiero, gdy obie lampy mają nowe hasło.
- **Plan „2b” — punkty 1–3 zaimplementowane 2026-10-29** (`scripts/wifi_secret.py`, `config.cpp` bez wartości,
  pusty fallback = brak `WiFi.begin()`, `creds_fallback` w `/api/status` + napis w GUI); punkty 4–5
  zaimplementowane 2026-11-13 (FW 0.3.0, razem z etapem 4 panelu — szczegóły niżej w „Panel dotykowy jako sterownik”):
  1. `scripts/ota_secret.py` (albo osobny `scripts/wifi_secret.py`) czyta `IOT_WIFI_FALLBACK_SSID` /
     `IOT_WIFI_FALLBACK_PASSWORD` z `~/.secrets/iot.env` i generuje `$BUILD_DIR/generated/wifi_secret.h`
     (zapis tylko przy zmianie, bez `-D` w `build_flags` — inaczej pełny rebuild).
  2. `config.cpp`: `WIFI_SSID` / `WIFI_PASSWORD` z nagłówka; w repo żadnej wartości. Brak zmiennych → puste
     stałe + ostrzeżenie przy buildzie (nie błąd); pusty fallback = brak Wi-Fi do provisioningu.
  3. Użycie fallbacku = stan awaryjny: WARNING w logu + flaga w `/api/status` + badge w GUI.
  4. Lampa bez FRAM nie wysyła „ustaw na wszystkich” (`FT_ACTIVATE`) ani swojego katalogu/tombstone przez
     ESP-NOW; GUI blokuje „ustaw na wszystkich” z komunikatem o błędzie FRAM.
  5. Brak FRAM przy starcie → ponowna próba `initFRAM()` w `loop()` (np. co 60 s), po sukcesie normalny init
     biblioteki.

  Punkty 4–5 wynikają z reguły „awaria widoczna i bez maskowania”, nie z samych sekretów — można je wdrożyć osobno.
- **Panel dotykowy jako sterownik i awaria FRAM w ESP-NOW (2026-11-13, FW 0.3.0)** — plan:
  `home_display-iot/docs/PLAN_WDROZENIA.md`, etap 4.
  - Nowa ramka `FT_CTRL_HB` (typ 10, `CtrlHbBody`: nazwa 32 B, fw 12 B, IP) — heartbeat sterownika. Peer z
    `is_ctrl`: może wysyłać `FT_ACTIVATE`, `FT_MODE`, `FT_LIST_REQ`, `FT_PROG_REQ`; nie jest na liście lamp
    (`have_hb` = false), nie dostaje `LIST_REQ`, nie jest źródłem czasu ani licznika `programs_created`;
    przy pełnej tablicy peerów usuwany przed lampami. W GUI (Lamps) napis „panel: nazwa”.
  - `flags` w heartbeacie: bit0 osierocony program, bit1 awaria FRAM (`!isFramInitialized()`), bit2 awaria
    RTC (`!isRTCWorking()` — brak DS3231 albo brak poprawnego czasu). Zmiana flag = heartbeat od razu.
  - Lampa bez FRAM: nie odpowiada na `FT_LIST_REQ` / `FT_PROG_REQ`, sama nie wysyła `LIST_REQ`, nie wysyła
    `FT_ACTIVATE` ani `FT_MODE` (tryb przełączony w GUI działa tylko lokalnie), `api/program-activate-all` i
    `api/mode-all` zwracają 503 z komunikatem; heartbeat (z flagą) dalej wysyła.
  - Brak FRAM → `initFRAM()` co 60 s w `loop()`; po sukcesie restart (`restartWithLedsHeldLow()`) zamiast
    inicjalizacji biblioteki na żywo. Awaria FRAM w trakcie pracy (błędy zapisu) nadal nie jest wykrywana.
- **Wyjątek od reguły buzzera i krytycznego alarmu (wszystkie lampy — biała, czarna i trzecia, dołączona 2026-11-27):** lampa nie ma buzzera i go nie
  dostaje. Awarię widać na lampie (świeci programem fabrycznym albo wcale) i w GUI: badge „RAM ONLY” / błąd FRAM/RTC
  na pasku statusu, `fram_ok` / `rtc_ok` w `/api/status` (→ dashboard VPS). Uzasadnienie: lampa nie wykonuje
  działań, które mogą zaszkodzić zwierzętom (w przeciwieństwie do dozownika czy grzałki), a brak FRAM degraduje ją
  do programu fabrycznego.

---

## Do ustalenia przed kodowaniem szkieletu

Brak — wszystkie punkty blokujące szkielet są ustalone.

## Otwarte, nieblokujące szkieletu

- UX edytora: ◀▶ przesuwa krzywą (tak jest) czy karetkę; ▲▲▼▼ zmienia punkt (tak jest) czy całą krzywą w pionie;
  `SNAP_TOL` = 8 min (może za dużo); czy zostaje linia `#status`.
- Moc w W zamiast % (`id="power"`, zamiast `power_frac` także dla wentylatora) — plan pomiarów, model ze wspólnymi
  diodami, strona kalibracji w GUI i opcja INA226 (bocznik 10 mΩ): `POWER_CALIBRATION.md`. Dotychczasowe prądy
  z pomiarów zgrubne; zasilacz nie ograniczał prądu.
- Blokada PIN edycji GUI (jak w termostacie) — czy potrzebna; slot w FRAM zarezerwowany.
- Sprzęt: zakup FRAM; pomiary #3–#9 (mapowanie A/B/D → G/W/M, prądy, 62 vs 90 W, próg PWM, wentylator, test
  termiczny); #2 (R_pu) już opcjonalny; weryfikacja przetwornicy; prąd wsteczny 5V↔USB w XIAO C3.
- Piny FAN, I2C, DS18B20, przycisk, `gpio_hold` — nietestowane; testy już tylko na finalnym sprzęcie i kodzie
  (`pwm_test/` nie będzie dalej rozwijany).
- Prototyp HTML edytora nieuruchomiony w przeglądarce po stronie Claude (tylko logika w Pythonie).
- Master/slave: parowanie slave'a przez ESP-NOW (etap 2) — okno w GUI mastera + X25519, master wysyła SSID,
  hasło, kanał, losowy klucz grupy (niezależny od hasła Wi-Fi) i hasło admina; przy rotacji hasła Wi-Fi master
  najpierw rozsyła nowe poświadczenia. Czy robić — po etapie 1.
- Porządki (2026-12-12): `src/crypto/aes.cpp` i `sha256.cpp` to własne implementacje AES-256-CBC i SHA-256
  (~490 linii), dublujące mbedtls używany już w `auth_manager.cpp` i `espnow_sync.cpp`. Zamienić na
  `mbedtls_aes_crypt_cbc` / `mbedtls_md` (sprzętowy akcelerator C3), zachowując tryb CBC, IV z FRAM i padding —
  istniejące poświadczenia w FRAM odczytają się bez ponownego provisioningu. Osobny commit, przy przeróbce
  provisioningu slave'ów (master/slave), nie wcześniej.

## Nieaktualne w dokumentach (poprawić przed kodem)

- `CURVE_EDITOR_IMPLEMENTATION.md` §1–§4, §7: opisuje wariant Akima (RDP, long-press, ε, `MERGE_MIN` = 2,
  „punkty po RDP”). §5 pkt 3/6 i §7: v jako % „postrzegany” z gammą ~2,2 — teraz v = % mocy, γ = 1.
- `RL90_HANDOFF.md` §6 (termika): zamknięta pętla temperatury i derating — zastąpione feedforwardem; §9.3 i §13:
  programy niezmienne „do potwierdzenia” — już potwierdzone; §14: wskazuje
  `curve_editor.html` (Akima) zamiast wariantu linear.
- `docs/c6_bringup/`: stary test na C6 (historia z §5), zachowany tylko jako archiwum.

## Etap 1 — implementacja (2026-09-24)

- Moduły: `src/lamp/` (typy FRAM, obszar systemowy, biblioteka programów, silnik światła), `hardware/pwm_output`,
  własny sterownik FRAM I2C, `rtc_controller` z SNTP w tle (bez blokowania loop()), `core/lamp_lock`.
- API według `web/web_handlers.h`; GUI: status, lista programów (alfabetycznie), edytor (port prototypu),
  tryby Auto/Service z Night/Test Light (patrz „GUI trybów”), ustawienia ukryte pod „⚙ Settings”.
- Decyzje implementacyjne podjęte bez pytania (do weryfikacji):
  - aktywnego programu nie można skasować (przycisk ✕ wyłączony);
  - start z zasilania / po crashu: LEDC na 0 jako pierwsza instrukcja `setup()`, potem rampa od 0;
    bez czasu (brak DS3231 i NTP) kanały = 0, rampa w momencie pojawienia się czasu;
  - restart po OTA też przez `gpio_hold` (bez błysku), po nim wartość programu bez rampy;
  - WiFi łączy się w tle (termostat blokował `setup()` do 25 s — lampa byłaby ciemna);
  - blokada PIN usunięta z provisioningu (decyzja „czy potrzebna” wciąż otwarta);
  - GUI po angielsku jak w termostacie; preset nocny domyślnie 0,5 % na kanał.

## Etap 2 — ESP-NOW (2026-10-10)

- Moduł `src/network/espnow_sync`, zmiany w `program_store` (import, tombstone z innej lampy, program osierocony),
  `rtc_controller` (czas od innej lampy), API `GET /api/group`, `POST /api/program-activate-all`, karta „Lamps” w GUI.
- Decyzje implementacyjne podjęte bez pytania (do weryfikacji):
  - ramki ≤ 250 B (ESP-NOW v1), HMAC-SHA256 skrócony do 16 B; przeciw powtórkom `boot_id` (losowy przy starcie)
    + licznik. Ograniczenie: ramkę z poprzedniego uruchomienia innej lampy da się powtórzyć (zmiana `boot_id`
    jest akceptowana) — przy lampie akwariowej w domu do przyjęcia;
  - heartbeat broadcastem co 15 s i zaraz po zmianie katalogu/aktywnego; lampa offline po 45 s, zapominana po 1 h;
    wysyłanie tylko przy połączonym Wi-Fi (kanał AP); modem sleep wyłączony (`WiFi.setSleep(false)`);
  - skrót katalogu = CRC32 posortowanych id programów (bez tombstone). Tombstone idą razem z listą id przy
    wymianie list, więc rozjazd ringów tombstone między lampami nie powoduje ciągłej wymiany;
  - transfer: porcje 192 B, stop-and-wait, timeout 400 ms, 5 ponowień; po przerwaniu program zostanie pobrany
    przy następnej wymianie list. Pełna biblioteka (24) → program pominięty (log);
  - program aktywny skasowany na innej lampie = osierocony: zostaje w slocie (przeżywa restart dobowy), slot
    zwalniany dopiero po aktywacji innego programu. Zmiana nazwy na innej lampie programu aktywnego tutaj →
    lampa sama przechodzi na kopię (`parent_id` + ten sam payload), bez rampy;
  - kasowanie programu aktywnego na lampie online blokowane (409, ✕ wyłączony w GUI); lampa offline po powrocie
    dostaje program osierocony;
  - czas: korekta tylko od lampy z NTP w ostatnich 2 h, gdy własny NTP starszy; próg 2 s, najwyżej raz na
    10 min (bez czasu — od razu). Czas od innej lampy nie liczy się jako NTP (brak łańcucha lampa → lampa);
  - `programs_created` = max(własny, cudzy) z heartbeatu;
  - GUI: Activate przy lampach online pyta „This lamp / All lamps”; przycisk „Apply active program to all
    lamps”, gdy któraś lampa online ma inny aktywny; karta „Lamps” odświeżana co 5 s.
- GUI po teście (2026-10-10): nagłówek (`.logo`) = Device Name z provisioningu (`getDeviceID()`); w karcie
  „Lamps” nazwa tej lampy podkreślona, stan drugiej lampy jako ikona na lewym skraju (zielony ✓ = zsynchronizowana,
  czerwony ! = synchronizacja / offline), IP, czas, FW w podpowiedzi. Lista programów przeładowywana po zmianie
  aktywnego w `/api/status` i po zmianie własnego skrótu katalogu w `/api/group`.
