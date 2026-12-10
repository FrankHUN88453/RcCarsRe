# Skrypty Lua w modach

[English](LUA_SCRIPTING.en.md) | [Magyar](LUA_SCRIPTING.hu.md) | [Русский](LUA_SCRIPTING.ru.md) | **Polski**

RcCarsRe potrafi uruchamiać małe skrypty Lua dołączone do moda. Skrypt może odczytywać wyścig (trasa, okrążenia,
samochody, pozycje, czasy okrążeń), reagować na zdarzenia (okrążenie, punkt kontrolny, uderzenie, skok,
wyprzedzenie, pauza, koniec wyścigu ...) i robić rzeczy lokalne: rysować teksty, obrazy i prostokąty na HUD,
odtwarzać dźwięki, poruszać kamerą, zmieniać mgłę, słońce i oświetlenie, włączać wibracje pada, pisać do dziennika
oraz przechowywać własne ustawienia i statystyki. Skrypty nie mogą zmieniać wyścigu, samochodów ani plików gry, z jednym
wyjątkiem: skrypt trybu gry (rozdział 6, API 1.4) prowadzi zasady własnych wyścigów (na razie w grze jednoosobowej).

Językiem jest [Lua 5.4](https://www.lua.org/manual/5.4/) (Lua 5.4.9, licencja MIT, zob.
[LUA_LICENSE.txt](LUA_LICENSE.txt)). Ta strona opisuje wersję API **1.22**.

## 1. Przegląd

- Każdy włączony mod (folder lub zip w folderze `mods`, zob. [MODDING.pl.md](../MODDING.pl.md)) może zawierać pliki `.lua`.
- Każdy mod dostaje własny stan Lua. Mody nie widzą nawzajem swoich zmiennych globalnych.
- Mody są ładowane w kolejności ekranu Mody od dołu do góry: najpierw mod o najniższym priorytecie, na końcu górny.
- Gra wywołuje globalne funkcje zdarzeń skryptu (`onFrame`, `onLap`, ...), jeśli istnieją.
- Wszystko, co robi skrypt, zostaje na twoim komputerze: HUD, dźwięk, kamera, mgła, światła, pad, dziennik, jego
  własne pliki. Skrypty nigdy niczego nie wysyłają przez sieć i nie wpływają na innych graczy w wyścigu sieciowym.

## 2. Układ plików

```
mods\
  my_mod\                 (lub my_mod.zip z tą samą zawartością)
    main.lua              skrypt wejściowy (dowolny *.lua w katalogu głównym moda)
    scripts\
      hud.lua             skrypt wejściowy (dowolny *.lua bezpośrednio w scripts\)
      lib\util.lua        nie ładuje się sam: załaduj go przez rc.include("scripts/lib/util.lua")
    sounds\ding.wav       własny dźwięk moda dla rc.playSound("ding")
    textures\icon.png     własny obraz moda dla rc.hudImage(..., "icon", ...)
```

- Skrypty wejściowe: każdy `*.lua` w katalogu głównym moda i bezpośrednio w `scripts\`, w kolejności nazw.
- Pliki z głębszych folderów ładuje tylko `rc.include`.
- Skrypty i teksty są w UTF-8. Teksty są zamieniane na stronę kodową czcionki gry dla bieżącego języka.

## 3. Włączanie

W `RcCarsRe.ini` (obok `RcCarsRe.exe`), sekcja `[Modern]`:

| Klucz | Wartości | Domyślnie | Znaczenie |
|---|---|---|---|
| `Mods` | 0 / 1 | 1 | foldery mods są odczytywane (potrzebne dla skryptów) |
| `LuaScripts` | 0 / 1 | 1 | skrypty Lua modów działają |
| `LuaBudget` | 10000 .. 100000000 | 1000000 | ile instrukcji Lua może wykonać jedno wywołanie zdarzenia |

Ekran Mody (menu główne, „Mody”) włącza i wyłącza mody. **Zastosuj** od razu przeładowuje wszystkie skrypty: stare
stany są zamykane, a nowy zestaw modów jest ładowany.

Funkcje pada respektują też twoje własne ustawienia pada w tej samej sekcji: `Rumble` (0 = bez wibracji),
`LightBar` (`off` = pasek świetlny nigdy się nie zmienia) i `AdaptiveTriggers` (0 = bez efektów spustów). Skrypt
nie może włączyć tego, co wyłączyłeś.

## 4. Zdarzenia

Zdefiniuj je jako funkcje globalne. Wszystkie są opcjonalne.

| Zdarzenie | Kiedy |
|---|---|
| `onLoad()` | po załadowaniu skryptów wejściowych moda |
| `onMenu(name)` | zmienił się górny ekran: `main`, `options`, `quickrace`, `multiplayer`, `twoplayers`, `twosetup`, `players`, `newplayer`, `credits`, `ghost`, `garage`, `championship`, `champwin`, `mods`, `modsettings`, `pause`, `lobby`, `nethost`, `netjoin`, `race`, `results`, `none`, `other` |
| `onRaceStart(info)` | na starcie (GO); `info` to tabela `rc.race()` |
| `onFrame(dt)` | w każdej klatce (także w menu); `dt` = czas klatki w sekundach |
| `onLap(car, lap, lapTime)` | samochód ukończył okrążenie numer `lap` w `lapTime` sekund |
| `onCheckpoint(car, index)` | samochód minął punkt kontrolny `index` (1 = linia startu/mety) |
| `onHit(car, strength)` | gra przyznała uderzenie: 1 = „Hit!”, 2 = „Great hit!” |
| `onWater(car)` | samochód wjechał do wody |
| `onRespawn(car)` | samochód został odstawiony na trasę |
| `onObjectHit(car, name)` | (1.9) samochód potrącił luźny przedmiot poziomu (puszkę, piłkę, butelkę ...); `name` to nazwa przedmiotu na poziomie. Raz na potrącenie |
| `onRaceEnd(results)` | raz na wyścig, gdy startuje skrypt mety (wszyscy gracze dojechali) |
| `onOptionChanged(key, value)` | na stronie Ustawienia moda zmieniono opcję |
| `onBoost(car, on)` | (1.1) dopalacz samochodu zaczął (`true`) lub przestał (`false`) działać |
| `onJump(car)` | (1.1) samochód w wyścigu jest od 0,25 s w powietrzu (małe wyboje się nie liczą) |
| `onLand(car, airTime)` | (1.1) ten samochód znów jest na ziemi; `airTime` = sekundy w powietrzu |
| `onOvertake(car, otherCar, newPlace)` | (1.1) `car` zajął miejsce `newPlace`, wyprzedzając `otherCar` (sprawdzane raz na klatkę w trakcie wyścigu) |
| `onCollision(car1, car2, strength, kind)` | (1.1) kontakt: `kind` = `"car"` (dwóch zawodników; `strength` = prędkość zbliżania w km/h) lub `"roadcar"` (zawodnik i samochód drogowy; `car2` to `nil`, `strength` = prędkość zawodnika w km/h). Jedno wywołanie na parę, dopóki kontakt trwa (ponownie po 0,5 s bez kontaktu) |
| `onDogAttack(car)` | (1.1) pies zaczyna atak na `car`: zatrzymuje się i szczeka na niego (psy w grze nie gryzą; potrącenie psa to „Great hit!”, zob. `onHit`) |
| `onPause(kind)` | (1.1) wyścig wstrzymano: `kind` = `"menu"` (menu pauzy) lub `"quick"` (szybka pauza) |
| `onResume()` | (1.1) wyścig toczy się dalej po pauzie |
| `onChat(name, text)` | (1.1) przyszedł wiersz czatu sieciowego (także twoje własne); `name` = nadawca, `""` dla wierszy serwera i gry. Tylko do odczytu |
| `onCountdown(n)` | (1.1) odliczanie wyścigu, w tej samej chwili co cyfry i sygnały: `n` = 3, 2, 1 oraz 0 przy GO |

`car` to numer samochodu, 1 .. `rc.race().cars`. `results` to lista w kolejności miejsc; każdy element ma `car`,
`place`, `finished`, `time`, `bestLap` (brak, jeśli nie było), `lap`, `name`.

## 5. Opis API (tabela `rc`)

### Odczyt

| Funkcja | Zwraca |
|---|---|
| `rc.version` | wersja API (`"1.22"`) |
| `rc.modName` | nazwa moda |
| `rc.race()` | `{track, trackIndex, laps, time, state, cars, mode, checkpoints}`. `time` = zegar wyścigu z HUD w sekundach (-1 przed startem). `state` = `menu`, `prestart`, `racing`, `paused`, `finished` (gracz 1 dojechał), `results` |
| `rc.checkpoint(n)` | (1.18) punkt kontrolny `n` trasy (1 = `cp_1`, linia startu/mety; ten sam numer co `index` w `onCheckpoint`) jako `{index, name, x, y, z, distance}`: `name` = nazwa znacznika (`"cp_2"`), `x, y, z` = jego miejsce w tych samych współrzędnych świata co w `rc.car`, `distance` = metry wzdłuż trasy od `cp_1`. `nil` poza wyścigiem lub dla numeru, którego trasa nie ma; ich liczba to `rc.race().checkpoints`. Tryb gry z `checkpoints = false` też je ma, tylko ich nie używa |
| `rc.car(i)` | `{index, x, y, z, speed, gear, lap, lapTime, bestLap, raceTime, place, isPlayer, isAi, isGhost, player, finished, name}` lub `nil`. `speed` w km/h; `player` = 1 / 2 dla samochodu gracza; `raceTime` = czas samochodu od startu (zatrzymuje się na mecie); (1.8) `airTime` = sekundy od chwili, gdy koło samochodu ostatnio dotykało ziemi (na ziemi 0), `vy` = prędkość pionowa w m/s (ujemna podczas spadania); u przeciwników oba wynoszą 0; (1.9) `dir` i `up` = osie samochodu do przodu i w górę jako `{x, y, z}`, `spin` = jego prędkość kątowa w rad/s wokół osi świata (u przeciwników 0) |
| `rc.player(n)` | tabela samochodu gracza `n` (1 lub 2, domyślnie 1) lub `nil` |
| `rc.screen()` | `{w, h, menu, vr, split}`: rozmiar obrazu w pikselach, nazwa bieżącego ekranu, VR włączony, podzielony ekran |
| `rc.formatTime(seconds, format)` | (1.1) czas zapisany tak jak w grze: `"m:ss.hh"` jak zegar HUD (`0:15.89`), albo z `format = "short"` `"m:ss"` |

Czasy okrążeń działają jak w grze: `lap` wynosi 0, dopóki samochód po raz pierwszy nie przejedzie linii startu/mety,
a każdy czas okrążenia (także pierwszego) liczy się od przejazdu przez tę linię. Na pierwszym okrążeniu `lapTime`
jest więc mniejszy od `rc.race().time` o czas, w jakim samochód dojechał ze swojego miejsca startowego do linii.
Napis okrążenia, tabela wyników gry i `onLap` używają tych samych czasów.

### HUD (rysowany tylko w tej klatce: wywołuj go w każdej klatce z `onFrame`)

Współrzędne to wirtualny ekran 800 x 600 rozciągnięty na cały obraz (na podzielonym ekranie na oba widoki, w VR na
warstwę HUD). Kolory mają postać `0xAARRGGBB`.

| Funkcja | Znaczenie |
|---|---|
| `rc.hudText(x, y, text, color, size, align)` | tekst czcionką gry; `size` 1 = rozmiar tekstu HUD (podąża za skalą interfejsu i `HudScale`); `align` = `"left"` (domyślnie), `"center"`, `"right"` (x to lewa krawędź, środek lub prawa krawędź) |
| `rc.hudRect(x, y, w, h, color)` | wypełniony prostokąt (kolor domyślny `0x80000000`) |
| `rc.hudImage(x, y, w, h, texture, color, u0, v0, u1, v1)` | obraz; `texture` to własny plik moda (nazwa jako ścieżka, także z `.png` / `.dds` / `.csi` i w `textures\`), w przeciwnym razie tekstura gry o tej nazwie; uv domyślnie 0, 0, 1, 1 |

Najwyżej 512 elementów HUD na klatkę i 64 obrazy na mod.

### Dźwięk i dziennik

| Funkcja | Znaczenie |
|---|---|
| `rc.playSound(name, volume)` | odtwarza raz: własny plik moda (nazwa jako ścieżka, także z `.wav` / `.ogg` / `.mp3` / `.au` i w `sounds\` lub `sound\`), w przeciwnym razie dźwięk gry o tej nazwie; `volume` 0 .. 1 (domyślnie 1, razy głośność efektów gry). Zwraca `true`, gdy gra |
| `rc.log(...)` / `print(...)` | wiersz w `game_dbg.log` (i w konsoli -dev) |
| `rc.warn(...)` / `warn(...)` | wiersz ostrzeżenia (żółty w konsoli -dev) |

### Kamera (1.1)

| Funkcja | Znaczenie |
|---|---|
| `rc.camera{pos =, offset =, target =, car =, fov =, blend =}` | kamera wyścigowa gracza 1 zostaje zastąpiona do `rc.camera(nil)`. `pos = {x, y, z}`: położenie kamery w świecie; albo `offset = {x, y, z}` razem z `car`: położenie względem tego samochodu w jego własnych osiach (x w prawo, y w górę, z do przodu); bez obu zostaje położenie kamery gry. `target = {x, y, z}` lub `car = i`: na co patrzy (bez obu zostaje kierunek gry). `fov` = pionowy kąt widzenia w stopniach, 10 .. 150 (pojedynczy widok gry ma około 64). `blend` = w ile sekund płynnie przejść od kamery gry (0: od razu) |
| `rc.camera(nil)` | z powrotem do kamery gry (płynnie, w tym samym czasie `blend`) |
| `rc.cameraInfo()` | bieżąca kamera wyścigowa gracza 1: `{pos = {x, y, z}, dir = {x, y, z}, fov, override, blend}`, poza wyścigiem `nil`. `pos` / `dir` mają też pola `.x .y .z`; `override` = włączona kamera skryptu, `blend` 0 .. 1 |

Zastąpienie kamery działa tylko w wyścigu i tylko na widok gracza 1: na podzielonym ekranie widok gracza 2 zachowuje
kamerę gry, a w VR kamerą porusza gogle, więc tam zastąpienie jest pomijane (jedno ostrzeżenie w dzienniku).
Kamery menu nigdy się nie zmieniają. Wyjście z wyścigu i przeładowanie modów wyłączają zastąpienie.

### Pogoda i nastrój (1.1)

Zmieniają tylko to, co rysuje twój komputer. Każdy efekt wyłącza jego funkcja resetu, przekazanie `nil`,
automatycznie koniec wyścigu (tuż przed `onRaceEnd`, więc skrypt może tam ustawić nowy nastrój), wyjście z wyścigu
i przeładowanie modów. Gdy kilka modów ustawia ten sam efekt, wygrywa ostatnie wywołanie.

| Funkcja | Znaczenie |
|---|---|
| `rc.fog{color =, near =, far =, density =}` | mgła trasy: `color` = `0xRRGGBB`; `density` na metr 0 .. 1 (mgła gry jest wykładnicza, trasy używają 0,006 .. 0,026); `near` / `far` w metrach: z nimi i bez `density` mgła jest liniowa od `near` do `far`. Brakujące pola zachowują wartości trasy. Mgła jest widoczna tylko wtedy, gdy mgła gry jest włączona (opcje wideo) |
| `rc.resetFog()` | znów mgła trasy (jak `rc.fog(nil)`) |
| `rc.sun{dir = {x, y, z}}` lub `rc.sun{elevation =, azimuth =}` | kierunek słońca (w stronę słońca; kąty w stopniach, azymut obraca się od +z do +x): cienie w czasie rzeczywistym (`Shadows=realtime`) i oświetlenie samochodów |
| `rc.resetSun()` | znów słońce trasy |
| `rc.lights{intensity =, color =}` | latarnie tras (tylko przy `PointLights=1`): `intensity` = mnożnik ich siły 0 .. 8, `color` = `0xRRGGBB` zamiast ich własnego koloru. Zwraca `true`, gdy światła punktowe są włączone |
| `rc.resetLights()` | znów własne światło latarni |
| `rc.water{color =, alpha =}` | morze: `color` = odcień `0xRRGGBB`, `alpha` = mnożnik przezroczystości 0 .. 1 (przy `WaterFx=1` odcień barwi też płyciznę) |
| `rc.resetWater()` | znów własny wygląd morza |
| `rc.veil{color =, alpha =}` | (1.21) kolor nad gotowym obrazem 3D, pod HUD-em gry i własnym HUD-em skryptu: `color` = `0xRRGGBB`, `alpha` 0 .. 1 (domyślnie 0.5). `rc.veil(nil)` go zdejmuje; znika też na końcu wyścigu i po wyjściu z niego |

### Pogoda wyścigu i światła aut (1.16)

| Funkcja | Znaczenie |
|---|---|
| `rc.weather()` | pogoda wyścigu (wiersz Pogoda na stronie Quick race / w lobby sieciowym): wartość wiersza i identyfikator: `0, "default"` (pogoda samej trasy; także poza Quick race), w przeciwnym razie identyfikator pogody zarejestrowanej przez mod (1.20, zob. „Pogody”) |
| `rc.carLamps(car, kind, places, size)` | nocne światła modelu auta zamiast automatycznych (dla przednich świateł najpierw wbudowana tabela aut: Buggy i kilka aut z PS2 ich nie mają; potem siatki `FAR…` / `…LAMP…` modelu, bez nich bryła nadwozia): `car` = nazwa modelu (instancji auta, np. zarejestrowanego przez `rc.registerModel`, albo korzenia modelu, np. `"OVERKILL_MERG"`); `kind` = `"head"` (przednie), `"tail"` (tylne), `"roof"` (dachowe) lub `"siren"` (1.17: koguty, świecą tylko podczas przyspieszenia (boost): migająca pomarańczowa poświata i jej światło); `places` = `{{x, y, z}, ...}` w osiach auta, w metrach (x w prawo, y w górę, z do przodu, od początku układu auta), najwyżej 12; `{}` = brak świateł tego rodzaju; `nil` = znów automatyczne; `size` = średnica światła w metrach (domyślnie 0,024). Przednie i tylne: 1 lub 2 miejsca użyte tak, jak są, więcej uśredniane na stronę; dachowe: poświata w każdym miejscu, snop światła na stronę. Obowiązuje przez całą sesję gry (także w kolejnych wyścigach), nie wraca po końcu wyścigu. Zwraca `false`, gdy 32 auta mają już własne światła |
| `rc.carPart(car, kind, level, {move =, rotate =, scale =})` | część ulepszenia lub antena modelu auta przeniesiona gdzie indziej, tak jak edytor części (tools\rccars_carparts) zapisuje to w `scripts/lib/carparts.lua`: `car` = nazwa modelu (jak w `rc.carLamps`); `kind` = `"engine"` (część `booster_<level>`, rezonator), `"booster"` (`compressor_<level>`) lub `"antenna"` (siatka `ANTENNA`; `level` bez znaczenia, tylko `move`); `level` = 1 .. 4; `move` = `{x, y, z}` w metrach, `rotate` = `{x, y, z}` w stopniach (najpierw x, potem y, potem z), `scale` = mnożnik (domyślnie 1), wszystko w osiach auta wokół własnego miejsca części: wierzchołek trafia do (v - miejsce) scale rotate + miejsce + move. Działa za każdym razem, gdy auto jest składane (menu, garaż, wyścig); obowiązuje przez całą sesję. Jeszcze nie: wstawienie części z innego miejsca lub auta (`from` edytora). Zwraca `false`, gdy umieszczono już 64 części |
| `rc.carTires(car, texture)` | (API 1.19) tekstura opon dodanego modelu auta według ulepszenia opon, tak jak zmieniają ją auta gry: poziom 1 to `texture` (ta na modelu), poziomy 2 .. 4 to `<texture>_2` .. `<texture>_4` z folderu `Textures` moda (brakująca: poziom niżej). `car` to nazwa modelu; modele LOD podążają za nim |

### Odczucia pada (1.1)

`player` to 1 lub 2 (domyślnie 1). Funkcje zwracają `true`, gdy pad może teraz pokazać efekt.

| Funkcja | Znaczenie |
|---|---|
| `rc.rumble(strength, seconds, player)` | impuls wibracji: `strength` 0 .. 1 (razy twoje ustawienie `Rumble`), najwyżej 3 sekundy. Odczuwalny tylko podczas jazdy samochodu gracza w wyścigu, jak własna wibracja gry |
| `rc.lightBar(r, g, b, player)` | pasek świetlny DualSense / DualShock 4 w tym kolorze (każdy 0 .. 255) do `rc.lightBar(nil, player)`. Ma pierwszeństwo przed kolorem gry; przy `LightBar=off` nic się nie zmienia |
| `rc.triggers{right =, left =, player =}` | adaptacyjne spusty DualSense podczas jazdy samochodu gracza w wyścigu: każdy spust `"off"` lub `{mode = "resistance", start = 0 .. 1, force = 0 .. 1}` (stały opór od części `start` skoku). Do `rc.triggers(nil, player)`; przy `AdaptiveTriggers=0` nie działa |
| `rc.padHaptics(name, player, volume)` | dźwięk (własny plik moda lub dźwięk gry) na haptyce cewkowej DualSense, przez Bluetooth i USB: wymaga `PadHaptics=1` i `Rumble` powyżej 0; nie działa, gdy gra jest w tle lub wyścig jest wstrzymany. `volume` 0 .. 1, razy `PadHapticsVolume`. DualShock 4 nie ma cewek |

Przeładowanie modów kończy pasek świetlny i efekty spustów skryptu.

### Pliki własnego moda

| Funkcja | Znaczenie |
|---|---|
| `rc.readFile(path)` | bajty pliku jako ciąg albo `nil, komunikat`. Odczytywany jest tylko własny mod skryptu |
| `rc.readUserFile(suffix)` | (1.2) własny plik gracza `Saves\Mods\<mod>.<suffix>` obok `RcCarsRe.exe` (np. `"controls.ini"`: ustawienia, które przetrwają aktualizacje moda) albo `nil, komunikat`. Tylko ten folder i nazwa samego moda; `suffix`: litery, cyfry, `_ . -` |
| `rc.include(path)` | uruchamia raz plik `.lua` własnego moda i zwraca jego wynik (kolejne wywołania zwracają ten sam wynik), jak `require` |

### Ustawienia

Zapisywane w `Saves\Mods\<mod>.ini` obok `RcCarsRe.exe` (`<mod>.zip.ini` dla moda zip), sekcja `[Settings]`.

| Funkcja | Znaczenie |
|---|---|
| `rc.setting(key, default)` | zapisana wartość zamieniona na typ `default` (logiczna, liczba, ciąg); bez zapisanej wartości `default` albo wartość domyślna opcji |
| `rc.setSetting(key, value)` | zapisuje wartość logiczną, liczbę lub ciąg (`nil` usuwa); zapisuje plik od razu, więc nie wywołuj tego w każdej klatce |
| `rc.options{ ... }` | deklaruje opcje strony Ustawienia moda (niżej) |

Klucze: litery, cyfry, `_`, `.`, `-`, najwyżej 63 znaki. Wartości: najwyżej 1000 bajtów, bez znaków nowego wiersza.

### Statystyki (1.1)

Przechowywane osobno dla każdego moda w `Saves\Mods\<mod>.stats.ini` obok `RcCarsRe.exe` (`<mod>.zip.stats.ini`
dla moda zip), oddzielnie od ustawień i nigdy w zapisie gracza. Wartości to liczby lub ciągi (najwyżej 1000 bajtów),
najwyżej 1000 kluczy na mod, klucze jak w ustawieniach. Zmiany są trzymane w pamięci i zapisywane naraz na końcu
wyścigu, przy wyjściu z wyścigu, przy przeładowaniu modów i przy wyjściu z gry, więc funkcje można wywoływać
dowolnie często.

| Funkcja | Znaczenie |
|---|---|
| `rc.stats.get(key, default)` | zapisana wartość albo `default` (lub `nil`) |
| `rc.stats.set(key, value)` | zapisuje liczbę lub ciąg; `nil` usuwa klucz |
| `rc.stats.add(key, n)` | dodaje `n` (domyślnie 1) do liczby (brakujący klucz liczy się jako 0) i zwraca nową wartość |

### Strona ustawień

```lua
rc.options{
  {key = "showLap", type = "bool", label = "Show lap time", default = true},
  {key = "size", type = "slider", min = 0, max = 10, step = 1, default = 5, label = "Size"},
  {key = "mode", type = "enum", values = {"small", "big"}, default = "small", label = "Mode",
   labels = {"Small", "Big"}},
}
```

- `label` (i każdy element `labels`) to ciąg albo tabela według języka: `{en = "...", hu = "...", ru = "...", pl = "..."}`.
- Załadowany mod z opcjami ma aktywny przycisk **Ustawienia** na ekranie Mody. Jego strona używa własnych elementów
  menu gry (przełączniki, suwaki, przyciski); zmiany są zapisywane od razu i uruchamia się
  `onOptionChanged(key, value)`.
- `rc.setting(key)` zwraca wartość opcji; przycisk **Wartości domyślne** na stronie przywraca wartości domyślne.
- Strona pokazuje 10 opcji naraz; gdy jest ich więcej, obok pojawia się własny pasek przewijania gry. Przewija się
  kółkiem myszy, paskiem przewijania, klawiszami W górę / W dół za pierwszym lub ostatnim wierszem albo Page Up /
  Page Down.

### Wejście, pauza, HUD i zrzuty ekranu (1.2)

To elementy do budowy trybu fotograficznego, kamery powtórek i podobnych narzędzi. Wszystkie działają tylko na
twoim komputerze.

| Funkcja | Znaczenie |
|---|---|
| `rc.input.key(name)` | `true`, dopóki klawisz jest wciśnięty. Nazwy: litery `"A"` .. `"Z"`, cyfry, `"F1"` .. `"F24"`, `"Space"`, `"Enter"`, `"Esc"`, `"Tab"`, `"Backspace"`, `"Shift"`, `"Ctrl"`, `"Alt"`, `"Up"`, `"Down"`, `"Left"`, `"Right"`, `"PageUp"`, `"PageDown"`, `"Home"`, `"End"`, `"Insert"`, `"Delete"`, `"Plus"`, `"Minus"`, `"Comma"`, `"Period"`, `"MouseLeft"`, `"MouseRight"`, `"MouseMiddle"` |
| `rc.input.pressed(name)` | `true` w klatce, w której klawisz wciśnięto |
| `rc.input.mouse()` | `{dx, dy, wheel, left, right, middle}`: ruch myszy i ząbki kółka w tej klatce, jej przyciski |
| `rc.input.pad(player)` | `{lx, ly, rx, ry, lt, rt, kind, buttons = {..}, pressed = {..}}` lub `nil` bez pada. Gałki -1 .. 1 (w górę dodatnio), spusty 0 .. 1, `kind` = `"xinput"`, `"ds4"`, `"dualsense"`. Nazwy przycisków (każdy także w `pressed`, true w klatce wciśnięcia): `a` / `cross`, `b` / `circle`, `x` / `square`, `y` / `triangle`, `lb` / `l1`, `rb` / `r1`, `back` / `view` / `share` / `create` / `select`, `start` / `menu` / `options`, `ls` / `l3`, `rs` / `r3`, `guide` / `ps`, `touchpad`, `mute`; w `buttons` jest też krzyżak: `up`, `down`, `left`, `right` |
| `rc.input.capture(on)` | gdy włączone, sterowanie samochodem i Esc / Start menu pauzy nie dostają klawiszy ani przycisków: używa ich skrypt (np. gałek do swobodnej kamery) |
| `rc.pause(on)` | zatrzymuje wyścig jak menu pauzy (zegar wyścigu, fizyka, SI, woda, cząsteczki, animacje, dźwięki), bez menu. W wyścigu sieciowym zwraca `false` |
| `rc.timeScale(s)` | spowolnienie, `s` 0,05 .. 1 (1 = normalnie). W wyścigu sieciowym `false`. Do pełnego zatrzymania służy `rc.pause` |
| `rc.hud(show)` | `false` ukrywa własny HUD gry (kokpit, wskaźniki, strzałkę, mapę, listę zawodników, komunikaty, wiersze czatu, ShowFps); `rc.hudText` / `rc.hudImage` / `rc.hudRect` skryptu nadal się rysują |
| `rc.screenshot{hideScriptHud =, scale =}` | zapisuje następną klatkę jako PNG w folderze `Screenshots` obok `RcCarsRe.exe` i zwraca nazwę pliku. `hideScriptHud` (domyślnie `true`) pomija w tej klatce elementy HUD skryptu. Powstaje tylko `scale = 1` (klatka tak, jak widać) |
| `rc.graphics{shadows =, reflections =}` | (1.3) przełącza `Shadows` / `Reflections` na tę sesję: każde `"original"`, `"realtime"` lub `"off"` (brakujące pola zostają). `rc.graphics()` zwraca bieżące `{shadows, reflections}`. Ini nie jest zapisywane: gra wraca do jego wartości na końcu wyścigu, przy wyjściu z wyścigu, przy przeładowaniu modów i przy błędzie skryptu. Pierwsze przełączenie na realtime tworzy mapy cieni / kostki odbić (krótkie przycięcie, kilkaset MB pamięci wideo); kolejne przełączenia z nich korzystają. Dozwolone w wyścigach sieciowych (zmienia się tylko twój obraz) |

- `rc.camera{...}` przyjmuje też `roll = stopnie` (dodatnio zgodnie z ruchem wskazówek zegara) i działa także
  podczas pauzy wyścigu.
- Wejście jest odczytywane tylko wtedy, gdy okno gry jest na pierwszym planie i nikt nie pisze w polu tekstowym
  (pole menu, wiersz czatu sieciowego). Działa zarówno tylko z klawiaturą, jak i tylko z padem.
- Niedostępne (renderer nie ma taniej drogi): głębia ostrości, zrzuty `scale = 2`, ekspozycja / nasycenie. Do
  nastroju służą `rc.fog`, `rc.sun`, `rc.lights` i `rc.water`.
- Bezpieczeństwo: pauzę, ukryty HUD, przechwycenie wejścia, spowolnienie i kamerę gra zwalnia na końcu wyścigu, przy
  wyjściu z wyścigu, przy przeładowaniu modów oraz gdy skrypt ma błędy lub zostaje wyłączony, więc wadliwy skrypt
  nigdy nie zostawi gry zatrzymanej ani bez HUD.

### Budowa trybu fotograficznego

Przykładowy mod `photo_mode` (w `docs/modding/examples/`) to pełny tryb fotograficzny w jednym skrypcie. Jego rdzeń:

```lua
local on, pos, yaw, pitch = false, nil, 0, 0

local function enter()
  local c = rc.cameraInfo()
  if not c or not rc.pause(true) then return end      -- brak kamery wyścigu albo wyścig sieciowy
  rc.hud(false)
  rc.input.capture(true)
  pos = {c.pos.x, c.pos.y, c.pos.z}
  yaw, pitch = math.atan(c.dir.x, c.dir.z), math.asin(c.dir.y)
  on = true
end

local function leave()
  rc.camera(nil); rc.hud(true); rc.input.capture(false); rc.pause(false)
  on = false
end

function onFrame(dt)
  if rc.input.pressed("P") then if on then leave() else enter() end return end
  if not on then return end
  if rc.input.pressed("Esc") then leave() return end
  local m = rc.input.mouse()
  yaw, pitch = yaw + m.dx * 0.003, math.max(-1.5, math.min(1.5, pitch - m.dy * 0.003))
  local fx, fy, fz = math.sin(yaw) * math.cos(pitch), math.sin(pitch), math.cos(yaw) * math.cos(pitch)
  local go = (rc.input.key("W") and 1 or 0) - (rc.input.key("S") and 1 or 0)
  pos = {pos[1] + fx * go * 6 * dt, pos[2] + fy * go * 6 * dt, pos[3] + fz * go * 6 * dt}
  rc.camera{pos = pos, target = {pos[1] + fx, pos[2] + fy, pos[3] + fz}}
  if rc.input.pressed("F12") then rc.screenshot{hideScriptHud = true}; rc.stats.add("photos") end
  rc.hudText(400, 580, "F12 photo, P leave", 0xffffffff, 0.7, "center")
end
```

Pełny przykład lata swobodnie: W / S wzdłuż spojrzenia (także w górę i w dół), A / D w bok (poziomo, przechył go nie
obraca), Shift / Ctrl prosto w górę / w dół, Q / E przechył, Space szybciej, mysz rozgląda się, kółko przybliża, F12
robi zdjęcie, P / Esc wychodzi; na padzie gałki, spusty (w dół / w górę), bumpery (przechył), krzyżak (zoom), A
(zdjęcie) i Back / View / Share / Create (wł. / wył.). Bez wejścia kamera stoi: gałki i spusty przechodzą przez
martwe strefy (0,2 / 0,1), nie ma bezwładności.

Jego przypisania są w zwykłym pliku tekstowym moda, `photo_mode\controls.ini`, po jednym `akcja=klawisz` w wierszu z
komentarzem (sekcje `[Keyboard]` i `[Pad]`, martwe strefy jako `deadzone=` / `triggerDeadzone=`). Skrypt czyta go
przez `rc.readFile` przy ładowaniu (więc także po Zastosuj i przy szybkim przeładowaniu -dev: zmieniony `.ini` /
`.txt` moda-folderu przeładowuje jego skrypty) i przy każdym włączeniu trybu; nieznana nazwa daje żółte ostrzeżenie,
a dla tej akcji zostaje wartość domyślna. Nazwy klawiszy: `A` .. `Z`, `0` .. `9`, `F1` .. `F12`, `Ctrl`, `Shift`,
`Alt`, `Space`, `Tab`, `Enter`, `Esc`, `Up`, `Down`, `Left`, `Right`, `MouseLeft`, `MouseRight`, `MouseMiddle`,
`WheelUp`, `WheelDown`, `None`; nazwy przycisków pada jak w `rc.input.pad`. Własna kopia gracza w
`Saves\Mods\photo_mode.controls.ini` obok `RcCarsRe.exe` (czytana przez `rc.readUserFile("controls.ini")`) ma
pierwszeństwo i przetrwa aktualizacje moda.

W trybie fotograficznym R (na padzie Y / Triangle) włącza i wyłącza cienie i odbicia w czasie rzeczywistym (`realtimeGfx=` w controls.ini); wyjście przywraca wartości z ini.

## 6. Tryby gry (1.4)

Mod może dodać **tryb gry**: własne zasady na zwykłej trasie, gracz przeciw samochodom SI. Mod, który wywołuje
`rc.registerMode` w swoim `onLoad`, pojawia się w wierszu **Tryb** ekranu Szybki wyścig (strona podsumowania wyścigu,
pod umiejętnościami rywali): *Wyścig* (zwykły wyścig) i każdy zarejestrowany tryb pod swoją nazwą w języku gry. Wyścig
trybu wczytuje wybraną trasę jak zwykle; liczba rywali SI zależy od umiejętności (łatwy 3, normalny 4, trudny 5), nie
więcej niż `maxCars` trybu.

### Teksty w czterech językach

Każdy tekst API może być napisem albo tabelą języków `{en = "...", hu = "...", ru = "...", pl = "..."}`. Wybiera
bieżący język gry (ten sam co w menu, `[Modern] Language`); gdy nie ma dla niego tekstu albo język jest inny, użyty
zostaje angielski, a bez niego pierwszy dostępny.

| Funkcja | Znaczenie |
|---|---|
| `rc.lang()` | język gry: `"en"`, `"hu"`, `"ru"`, `"pl"` albo nazwa folderu języka małymi literami |
| `rc.text(t)` | tekst tabeli języków `t` w bieżącym języku (napis wraca bez zmian) |

### Rejestracja trybu

```lua
rc.registerMode{
  id = "zombies",                                   -- litery, cyfry, _ . - (unikalny)
  name = {en = "Zombies", hu = "Zombik", ru = "Зомби", pl = "Zombie"},
  description = {en = "...", hu = "...", ru = "...", pl = "..."},
  minCars = 2, maxCars = 6,                          -- 1 .. 6
  checkpoints = false,                               -- bez punktów kontrolnych, strzałki GPS, okrążeń i mety
  laps = false,                                      -- bez licznika okrążeń (domyślnie: jak checkpoints)
  ai = "script",                                     -- "script": samochody SI słuchają rc.ai; "race": ścigają się
  respawn = false,                                   -- gra nie przywraca samochodów (domyślnie true)
  hidden = true,                                     -- (1.12) nie ma go w wierszu Mode w Quick race: uruchamia go tylko rc.startRace{mode =}
  hud = {racerList = false, place = false, lap = false, wrongWay = false},   -- części HUD, które tryb ukrywa
}
```

Przy `checkpoints = false` wyścig nie ma punktów kontrolnych, strzałki GPS, znaku złego kierunku, liczenia okrążeń
ani mety; obrazek miejsca jest ukryty. Do gry należy tylko start (3, 2, 1, GO); po GO wyścig prowadzi skrypt trybu i
kończy go przez `rc.mode.finish`. Samochód, który wpadnie do wody albo spadnie z trasy, wraca na najbliższy punkt
linii jazdy SI (przy `respawn = false` zamiast tego decyduje tryb).

### Zdarzenia trybu (tylko do własnego moda trybu)

| Zdarzenie | Kiedy |
|---|---|
| `onModeLoad(info)` | wyścig trybu się pojawił (od pierwszej klatki, przed odliczaniem startu), i znowu przy *Jeszcze raz*. Tu ustaw wygląd trybu (mgła, tło dźwiękowe) |
| `onModeStart(info)` | przy GO. `info` = tabela `rc.race()` oraz `id`, `player` (samochód gracza), `minCars`, `maxCars` |
| `onModeFrame(dt)` | w każdej klatce, gdy trwa wyścig (nie w pauzie i nie po mecie) |
| `onModeTimer()` | czas `rc.mode.timer` dobiegł 0 |
| `onModeEnd()` | raz, po `rc.mode.finish` |
| `onRespawnBlocked(car, reason)` | przy `respawn = false`: gra przywróciłaby samochód. `reason` = `"water"` (2 s pod wodą), `"bounds"` (poza poziomem), `"zone"` (strefa upadku), `"key"` (przycisk Reset gracza), `"flip"` (samochodu na dachu nie dało się postawić na koła), `"stuck"` (fizyka uznała go za zablokowany), `"timed"`, `"aiemu"`. Najwyżej raz na sekundę na samochód |

Zwykłe zdarzenia (`onRaceStart`, `onCollision`, `onFrame`, ...) nadal trafiają do każdego moda.

### Sterowanie trybem (wywołać może tylko skrypt działającego trybu)

| Funkcja | Znaczenie |
|---|---|
| `rc.mode.countdown(seconds, text)` | duże odliczanie na środku ekranu (cyfry kokpitu), potem `text` przez 1,5 s |
| `rc.mode.message(text, seconds, color)` | komunikat pod środkiem ekranu (domyślnie 3 s, biały; `0xRRGGBB`) |
| `rc.mode.timer(seconds)` | górny zegar HUD pokazuje pozostały czas (w ostatnich 10 s na czerwono); `nil` / 0 wyłącza |
| `rc.mode.timeLeft()` | pozostałe sekundy, `nil` bez zegara |
| `rc.mode.clock()` | sekundy od startu trybu (GO), bez pauz |
| `rc.mode.active()` | id działającego trybu, `nil` w zwykłym wyścigu (może wywołać każdy mod) |
| `rc.mode.freeze(car, on)` | zatrzymuje samochód (bez gazu, hamulec), np. na przewagę |
| `rc.mode.listText(car, text, color)` | lista zawodników HUD pokazuje ten tekst zamiast straty (`nil`: znowu strata) |
| `rc.mode.finish(results, title)` | kończy wyścig: wszystkie samochody kończą, potem meta gry i jej strona wyników z tymi wierszami. `results` = `{{car =, place =, text =}, ...}`; `title` (domyślnie nazwa trybu) to nagłówek kolumny tekstu |
| `rc.mode.holdEnd{seconds =, skippable =}` | po `rc.mode.finish`: strona wyników gry pojawi się `seconds` (domyślnie 20, najwyżej 60) sekund później — na scenę końcową. `skippable = false` (domyślnie): przyciski gracza w tym czasie nic nie robią, menu pauzy się nie otwiera (zamknięcie okna nadal kończy grę). Błąd skryptu albo przeładowanie od razu kończy wstrzymanie |
| `rc.mode.showResults()` | wstrzymana strona wyników teraz |
| `rc.mode.holdStart(on)` | (1.13) dopóki `on`, odliczanie startu (3, 2, 1, GO) czeka — na intro przed wyścigiem (ujęcia kamery, teksty); samochody drogowe poziomu w tym czasie już jeżdżą. Wyłącza się wywołaniem z `false`, samo po 90 s klatek gry, po wyjściu z wyścigu albo gdy wyścig trybu pojawia się ponownie (`onModeLoad` i *Jeszcze raz* go zerują: włączaj w `onModeLoad` albo później). Tylko w grze jednoosobowej (w wyścigach sieciowych ignorowane). Zwraca nowy stan; w logu "Game modes: the start's countdown held / released" |
| `rc.mode.respawn(on)` | przywracanie samochodów przez grę wł. / wył. na ten wyścig (wartość początkowa to `respawn` z `registerMode`). Wyłączone: samochód na boku lub dachu po 2 s staje na koła w miejscu (także gracza), ale nigdzie nie jest przenoszony |
| `rc.mode.respawnCar(car)` | tryb przywraca samochód na najbliższy punkt linii jazdy SI (działa też przy `respawn = false`) |
| `rc.setCarTeam(car, n)` | drużyna samochodu (dowolna liczba; `rc.car(i).team`) |
| `rc.setCar(car, {model =, paint =, physics =})` | samochód zmienia się w inny samochód RC gry: `model` = `"Overkill"`, `"Buggy"` albo `"Warhammer"`, `paint` = 1 .. 4 (malowania garażu), `physics` = `true` (domyślnie: jeździ też z fizyką tego samochodu) albo `false` (tylko wygląd). `rc.setCar(car, nil)`: znowu własny samochód. Samochód zachowuje ulepszenia, dźwięki i ruch |
| `rc.carName(car)` | nazwa zawodnika |
| `rc.distance(car1, car2)` | odległość między dwoma samochodami w metrach |

Intro przed startem (1.13):

```lua
function onModeLoad(info) rc.mode.holdStart(true) end   -- na końcu intro rc.mode.holdStart(false)
```

`rc.car(i)` ma też (1.4) `team`, `model` (`""` własny), `paint` (0 własne), `frozen` i `contacts`: samochody, których
dotknął w tej klatce (`{2, 4}`).

### Rozkazy dla SI (`ai = "script"`)

`rc.ai(car, order)` prowadzi samochód SI (samochodu gracza nigdy; wtedy zwraca `false`). SI jeździ po grafie dróg
zbudowanym z linii jazdy SI trasy (punkty przy wodzie i urwiskach są oznaczone: tam zwalnia i trzyma się z dala od tej
strony), szuka najkrótszych dróg, po zablokowaniu omija przeszkodę, a gdy tryb pozwala na przywracanie, przywraca
samochód, który ciągle się blokuje.

| Rozkaz | Znaczenie |
|---|---|
| `{mode = "chase", target = car}` | wjeżdża w ten samochód: dopóki daleko — drogą, w promieniu 8 m — prosto na niego (trochę przed nim wg jego prędkości) |
| `{mode = "chase", targets = {cars}}` | to samo dla najbliższego drogą z tych samochodów; cel zmienia tylko, gdy inny jest wyraźnie bliżej (domyślnie: wszystkie samochody innej drużyny) |
| `{mode = "flee", from = {cars}, caution = m}` | ucieka od tych samochodów (domyślnie: wszystkich innej drużyny): do miejsca w promieniu 30 m drogą najdalszego od nich (najbliższy liczy się najbardziej), którego droga trzyma się `caution` metrów (domyślnie 6) od nich; osaczony — drogą z największym zapasem, obok ścigającego; omija ścigającego tuż przed sobą |
| `{mode = "stop"}` | stoi na hamulcu |
| `{mode = "path"}` | znowu zwykła linia wyścigowa |

Każdy rozkaz przyjmuje `speed` = 0,1 .. 1, gaz (domyślnie 1). Zablokowany samochód (ok. 2 s bez postępu) bada drogę
przed sobą w lewo i w prawo (ściany poziomu, woda i urwiska liczą się jako przeszkoda), cofa się, odwracając przód od
przeszkody, objeżdża ją po wolniejszej stronie przez punkt pośredni i jedzie dalej; przez 4 s trzyma się tej strony,
żeby nie próbować tej samej linii. Przy dozwolonym przywracaniu samochód zablokowany trzy razy w ciągu 12 s wraca.

### Dźwięki i tło dźwiękowe poziomu (1.4)

| Funkcja | Znaczenie |
|---|---|
| `rc.playSound(name, {volume =, loop =, car =, pos =, object =, minDist =, maxDist =, pan =, panTo =})` | dźwięk z uchwytem (`false`, gdy nie gra). `loop = true`: do `rc.stopSound`. `car = i` / `pos = {x, y, z}`: w świecie, przez DirectSound 3D, jak dźwięki samej gry: pełna głośność w promieniu `minDist` (5) metrów od kamery, dalej ciszej, za `maxDist` (60) już nie ciszej, słychać go z jego strony (dźwięk samochodu podąża za nim; na podzielonym ekranie bez kierunku). (1.14) `object = "nazwa"`: przy obiekcie poziomu o tej nazwie (instancja poziomu, np. samochód drogowy albo przedmiot) i podąża za nim, jak dźwięk samochodu za samochodem; błąd, gdy poziom nie ma takiego obiektu. `pan` = -1 .. 1 albo `panTo = {x, y, z}`: z tej strony, jak widzi kamera. Najwyżej 16 na mod naraz; wszystkie milkną po wyjściu z wyścigu |
| `rc.stopSound(handle)` | zatrzymuje go |
| `rc.soundPlaying(handle)` | `true`, dopóki gra |
| `rc.object(name)` | (1.14) obiekt poziomu (instancja poziomu według nazwy) w wyścigu: `{x, y, z, roadcar, driving}`; `roadcar` = `true` dla samochodu drogowego, `driving` = `true`, dopóki ten samochód drogowy jedzie swoją trasą (nie stoi i nie jest ukryty); `nil`, gdy poziom nie ma takiego obiektu albo nie ma wyścigu |
| `rc.roadcarSound(name, on)` | (1.14) `false` wycisza własny dźwięk klasy samochodu drogowego (kanał Roadcar / Roadcar_slow poziomu) dla skryptu, który daje mu własny dźwięk (`rc.playSound(name, {object = ..., loop = true})`); `true` (albo bez argumentu) go przywraca. Zwraca `true`, gdy poziom ma taki samochód drogowy; obowiązuje do wyjścia z poziomu |
| `rc.listModFiles(folder, pattern)` | własne pliki moda w tym folderze o pasujących nazwach (`*`, `?`), np. `rc.listModFiles("sounds", "hit*.wav")`; puste pliki są pomijane (z ostrzeżeniem) |
| `rc.levelAmbient(on, music)` | `false` wycisza zapętlone tło dźwiękowe poziomu (pętle tła, morze, strumienie i wodospady; dźwięki jednorazowe, np. uderzenie w przedmiot lub kamień, i głosy zostają, tak jak dźwięki samochodów, efektów i skryptów); `music` = dB muzyki wyścigu (0 jak ustawiono, -100 cisza; muzyka menu się nie zmienia). Wraca po wyjściu z wyścigu, przeładowaniu i zatrzymaniu skryptów moda |
| `rc.fog{...}` | (1.4) zwraca `true`, gdy mgła gry jest widoczna (Opcje / Wideo: mgła wł.) |
| `rc.hudParts{racerList =, place =, lap =, gps =, map =, timer =, speedo =, boost =, wrongWay =}` | `false` ukrywa tę część HUD gry (listę zawodników, miejsce, licznik okrążeń, strzałkę GPS, minimapę, zegar, prędkościomierz, wskaźnik dopalacza, znak złego kierunku i jego dźwięk), `true` znowu pokazuje; bez argumentu tabela tego, co widać. Wraca po wyjściu z wyścigu, przy *Jeszcze raz*, przeładowaniu i zatrzymaniu skryptów |
| `rc.textWidth(text, size)` | szerokość tekstu `rc.hudText` w jednostkach 800 x 600 przy tym rozmiarze (ze skalą interfejsu i HudScale), do wyśrodkowania i wyrównania tekstów; `rc.hudText` przyjmuje też jako ostatni argument `{align = "center"}` (albo `"right"`) |
| `rc.replaceTexture(gameTexture, modFile)` | tekstura gry o tej nazwie (już wczytana, np. skóra przechodnia albo mewy) pokazuje obraz moda (`.png` / `.dds` / `.csi`, także w `textures\` lub `skins\`) do `rc.restoreTexture(name)` / `rc.restoreTextures()`; zostaje po przeładowaniu tekstur; wraca sama po wyjściu z wyścigu, przy *Jeszcze raz*, przeładowaniu i zatrzymaniu skryptów. W odróżnieniu od pliku w folderze `Textures\` moda działa tylko, dopóki skrypt tego chce |

### Ścieżki kamery (1.4)

| Funkcja | Znaczenie |
|---|---|
| `rc.cameraPath{points = {{pos =, target =, fov =, roll =}, ...}, duration =, ease =, blend =}` | kamera wyścigowa gracza 1 przelatuje przez punkty: gładka krzywa przez miejsca i druga przez cele, `fov` / `roll` pomiędzy, w `duration` sekund (domyślnie 10), `ease` = `"inout"` (domyślnie), `"in"`, `"out"`, `"linear"`, przechodząc od kamery gry w `blend` sekund. Potem zostaje w ostatnim punkcie. Najwyżej 16 punktów; `rc.camera(...)` albo `rc.cameraPath(nil)` kończy; kończy się razem z wyścigiem |

Mgła, słońce, światła, woda i kamera trybu zostają na jego ekranie końcowym (zwykły wyścig resetuje je na mecie);
resetują się po wyjściu z wyścigu, przy *Jeszcze raz* i przy przeładowaniu. *Jeszcze raz* (na stronie wyników,
restart z menu pauzy, sieciowe „jeszcze raz”) zwalnia wszystko jak wyjście z wyścigu: kamerę i jej ścieżkę,
wstrzymanie końca, pauzę i spowolnienie, ukryty HUD i jego części, przechwycenie wejścia, wygląd, dźwięki i tło
dźwiękowe, zamiany `rc.setCar` (każdy samochód znowu własny, z własnym malowaniem i fizyką), drużyny, teksty listy,
rozkazy SI, blokadę przywracania, zegary i komunikaty; potem tryb zaczyna się od nowa (`onModeLoad`, `onModeStart`).
Dopóki tryb trzyma muzykę wyścigu w ciszy (`rc.levelAmbient(false, -100)`), muzyka strony wyników też milczy, żeby
słychać było własny dźwięk końcowy trybu; muzyka wraca po wyjściu z wyścigu. Pliki dźwiękowe: `.wav` (PCM albo
Microsoft ADPCM), `.ogg`, `.mp3`, `.au`.

### Wyścigi sieciowe (1.5)

Tryby działają także w wyścigu sieciowym. Host wybiera tryb w lobby poleceniem czatu `/mode <id>` (`/mode` wypisuje
tryby, `/mode race` przywraca zwykły wyścig); mod trybu musi mieć każdy gracz. W wyścigu **skrypt trybu działa na
każdym komputerze, ale decyduje tylko skrypt hosta**:

| Wywołanie / zdarzenie | Co robi |
|---|---|
| `rc.mode.host()` | `true` na komputerze, którego skrypt decyduje: zawsze w grze jednoosobowej, w sieci tylko u hosta |
| `rc.mode.send(name, ...)` | decydujący skrypt ogłasza decyzję: `onModeEvent(name, ...)` działa tu od razu, a u klientów po nadejściu wiadomości. Wartości: `nil`, logiczne, liczby, napisy (najwyżej 32, 1000 bajtów). U klienta nic nie robi i zwraca `false` |
| `onModeEvent(name, ...)` | tutaj zmieniaj rundę (`rc.setCar`, `rc.setCarTeam`, `rc.mode.freeze` / `listText` / `message` / `timer` / `finish` ...), aby każdy komputer wykonał te same wywołania |
| `onModeLoad(info)` / `onModeStart(info)` | `info.network` (wyścig sieciowy) i `info.host` (decyduje ten komputer) |

- Decyduj tylko tam, gdzie `rc.mode.host()` jest prawdą (`onCollision`, `onModeTimer`, sprawdzenia w `onModeFrame`),
  a czas lub losowy wybór wysyłaj w wiadomości zamiast liczyć go ponownie na każdym komputerze.
- `onCollision` u hosta dostaje też kontakty, które klienci zgłaszają dla swoich samochodów; `onRespawnBlocked` działa
  tylko u hosta (klient zgłasza swój samochód); `rc.mode.respawnCar(car)` u hosta przywraca samochód innego gracza
  przez jego komputer.
- `rc.options`: opcja z `perPlayer = true` (obraz, dźwięk) zostaje u każdego własna; pozostałe mają podczas wyścigu na
  wszystkich komputerach wartość hosta (`rc.setting`).
- W wyścigu sieciowym nie ma samochodów SI (`rc.ai` zwraca `false`), `rc.setCar` zmienia fizykę tylko własnego
  samochodu, a przywrócony samochód wraca na miejsce startowe (punkty drogi pochodzą ze ścieżek SI).

### Przykład „Zombie”

`docs\modding\examples\zombies` to berek: po 10 s przewagi („Uciekaj!”) losowy samochód (twój albo SI) staje się zombie:
Warhammer w zielonym malowaniu moro, i jeździ jak on. Zombie, które dotknie ocalałego (zderzenie samochodów nie słabsze
niż ustawiona siła), zaraża go. Zombie wygrywają, gdy zarażeni są wszyscy; ocalali — gdy skończy się czas (domyślnie
5:00). Wyniki pokazują, kto przeżył i kto kiedy został zarażony. Zombie SI gonią najbliższego ocalałego osiągalnego
drogą, ocalali SI uciekają. Nad rundą wisi szarozielona mgła, tym gęstsza, im mniej ocalałych; przy zarażeniu pasek
świetlny pada robi się zielony i pad wibruje; `rc.stats` liczy rundy i wygrane jako zombie / ocalały. Zamiast listy
zawodników pokazuje własny pasek stanu (ocalali / zombie, pozostały czas, twoja rola). Strona ustawień: limit czasu
(1 .. 10 min), przewaga, siła zarażenia, mgła wł. / gęstość, agresja SI zombie, ostrożność SI ocalałych, tło dźwiękowe
wł. / głośność, bicie serca wł. / zasięg, co dzieje się z ocalałym, który wypadnie (staje się zombie / odpada), po
jakim czasie wypadnięte zombie wraca na drogę, kamera końcowa wł. / wył. Wszystkie teksty w czterech językach. W tym
trybie gra nie przywraca samochodów (`respawn = false`): samochód na dachu staje na koła w miejscu. Na końcu rundy
scena końcowa (nie w VR): przy wygranej zombie kamera wznosi się od ostatniej ofiary nad zebrane zombie, przy wygranej
ocalałych okrąża ich; wjeżdża tablica (czasy przetrwania, kto kogo złapał, ostatni ocalały, podsumowanie, twój
najlepszy czas przetrwania z `rc.stats`); nie da się jej pominąć, trwa tyle co scena albo dźwięk końcowy (najwyżej
30 s), potem pojawia się strona wyników. Aby zagrać, skopiuj folder `zombies` do folderu `mods` gry.

Jego dźwięki to własne pliki autora moda i **nie** należą do publicznego przykładu; włóż własne do folderu `sounds\`
moda (każdy brakujący jest pomijany z ostrzeżeniem): `zombie_ambient.mp3` (tło dźwiękowe rundy zamiast tła poziomu),
`thunder01.wav` (nowe zombie, słychać je na całej trasie z miejsca zdarzenia), `zombie_attack*.wav` (zarażające
zderzenie, przy obu samochodach), `heart_beat.wav` (twoje bicie serca od strony najbliższego zombie, szybsze, gdy się
zbliża), `zombie_outro.mp3` (wygrana zombie), `humans_win.wav` (wygrana ocalałych).

## 6a. Dodane samochody, nadwozia i malowania (1.6)

Mod może dodać samochody, nadwozia i malowania bez zastępowania tych z gry. Wywołaj przy ładowaniu skryptu:

```lua
-- a car with a chassis of its own (it drives as its base car unless it gives physics values)
rc.registerCar{
  id = "mycar", name = {en = "My car", hu = "Az autóm"},
  base = "Buggy",                   -- "Overkill", "Buggy" or "Warhammer" (or 1 .. 3)
  file = "RCCarsDB/mycar.sb",       -- a scene database of the mod
  model = "MyCar",                  -- its models: MyCar, MyCarLOD1, MyCarLOD2, MyCarLOD3
  skin = "mycar_sk", paints = 3,    -- the paints: textures mycar_sk1 .. mycar_sk3
  physics = {springLength = 0.17, wheelRad = {0.063, 0.063, 0.063, 0.063}},   -- optional: its own values
  physicsScale = {speedBaseMax = 0.93, tyresFront = 0.77, tyresRear = 0.77}, -- optional: factors on the base car's
}
-- one more body for a car (the game's or an added one): the same chassis and physics
rc.registerBody{id = "mybody", name = "My body", car = "Buggy",
                file = "RCCarsDB/mybody.sb", model = "MyBody", skin = "mybody_sk", paints = 2}
-- one more paint for a car's own body, or (body = "mybody") for an added body
rc.registerSkin{car = "Buggy", name = "Blue", texture = "myskin_a", texture2 = "myskin_b"}
```

- **`rc.registerCar`**: samochód z własnym podwoziem. Używa miejsca samochodu `base` w profilu gracza (można nim
  jechać, gdy gracz ma samochód bazowy), jego dźwięku i ulepszeń; nic nowego nie jest zapisywane. Bez `physics` /
  `physicsScale` jeździ dokładnie jak samochód bazowy. Z `price` (ceną; 1.15, rozdział 6c) sprzedaje go za to
  garaż, z własnymi ulepszeniami.
- **`rc.registerBody`**: inne nadwozie na istniejącym podwoziu: `car` to jeden z samochodów gry albo `id` dodanego
  samochodu. Jeździ jak ten samochód.
- **`rc.registerSkin`**: jeszcze jedno malowanie. Samo `car`: dla własnego nadwozia samochodu; `body`: dla dodanego
  nadwozia. `texture2` to druga (B) tekstura Buggy i Warhammera z gry, których nadwozia mają dwie. W lobby gry sieciowej przycisk „Next skin” strony Car setup przechodzi też przez zarejestrowane skiny (od 2026-12-10); gracz, który ma ten sam skin (te same nazwy tekstur), widzi go na tym samochodzie, pozostali pierwsze malowanie samochodu.
- Wybór samochodu w Szybkim wyścigu pokazuje samochody gry, każdy z dodanymi do niego nadwoziami, potem dodane
  samochody z ich nadwoziami. Wiersz **Skin** pod podglądem wybiera malowanie („-" = malowanie z profilu gracza).
  Wybory nie są zapisywane. Strona Wyścigu z duchem też je oferuje (od 2026-12-10); twój duch jedzie twoim samochodem. Gra sieciowa i podzielony ekran używają samochodów gry; garaż i mistrzostwa
  także samochodów i nadwozi zarejestrowanych z `price` (1.15, rozdział 6c).
- `file` to baza sceny (`.sb`) w modzie z modelami `<model>`, `<model>LOD1` .. `<model>LOD3`: cały samochód
  (podwozie i nadwozie), także dla nadwozia. Obiekty modelu odpowiadają obiektom samochodu bazowego
  (`WHEEL_FRONT_LEFT`, osie, części ulepszeń `booster_N` / `compressor_N` ...): gra bierze miejsca kół z modelu.
- Nadaj teksturom modelu własne nazwy moda, aby nie zastąpić tekstury innego samochodu. `skin` to początek nazw
  tekstur malowań; model musi wymieniać je wszystkie (`<skin>1` .. `<skin><paints>`).
- `physics` ustawia wartości w jednostkach gry, `physicsScale` mnoży wartości samochodu bazowego. Nazwy:
  `speedBaseMax`, `speedBoostMax` (km/h), `boostSpeedUp`, `boostSpeedDown`, `boosters`, `resonators`, `resonatorsForce`, `tyreUpgrades` (4 each), `tyresFront`, `tyresRear`, `angleDriftOn`, `speedDriftOn`, `coeffDriftRear`, `coeffDeepSand`, `coeffWater`, `speedAngMaxRel`, `frictionBearings`, `airResistance`, `angleSteer`, `springLength`, `springLenMin`, `springLenMax`, `springKPos`, `springKSpeed`, `springDx`, `springTouchPoint`, `springDz`, `coeffMomentOX`, `coeffMomentOZ`, `lenAxe`, `angleUpMax`, `angleDownMax`, `wheelRad` (6), `bodyRad` (4), `bodyPos` (4 x {x, y, z}), `centreMass`.
- Napęd odrzutowy (dla samochodu z silnikami odrzutowymi, jak CCCP z gry na PS2): podanie `jetForceForward` w `physics` włącza go dla tego samochodu. Działa według kodu gry z PS2 i **tylko w powietrzu** (gdy żadne koło nie dotyka ziemi); na ziemi samochód jedzie na kołach jak każdy inny. W powietrzu: samochód leci tam, gdzie jest skierowany (boczny znos zanika w czasie `jetSideDecayTime`), gaz pcha go wzdłuż poziomego kursu siłą `jetForceForward` (wsteczny połową), skręt pcha siłą `jetForceRotate` przy bocznym silniku (w odległości `jetLeverLen`), aż moment pędu skrętu osiągnie `jetMaxYawImpulse`, a samochód jest obracany do poziomu (kurs zostaje) z prędkością do 160 stopni na sekundę, więc ląduje na kołach. Siły nie są mnożone przez masę samochodu. Przyjmowane, ale nieużywane (odczytany kod PS2 też ich nie używa): `jetStabYawSpeed`, `jetStabRollSpeed`, `jetStabRollAngle`, `jetRotateMinSpeed`, `jetCoeffSand`, `jetCoeffGrass`; `jetPitchDecayTime` to stara nazwa `jetSideDecayTime`. `jetGravitySpeed = {..}` razem z `jetGravity = {..}` (do sześciu punktów, rosnące prędkości w km/h) uzależniają grawitację samochodu od prędkości, jak w samochodzie z PS2 (grawitacja gry to 10); samochód skacze wtedy wyżej i dalej.
- Dźwięki (1.7), dla `rc.registerCar` i `rc.registerBody`: `sound = "Overkill" | "Buggy" | "Warhammer"` (lub 1 .. 3) wybiera, zestawu dźwięków silnika którego samochodu gry używa samochód (domyślnie: bazowego); `sounds = {motor_accel1 = "mycar_accel", ...}` odtwarza pojedyncze dźwięki z plików moda: klucz to nazwa dźwięku gry (nazwy Overkilla działają dla każdego zestawu: `motor_accel1`, `motor_engine`, `motor_idle`, `motor_off`, `motor_reverse`, `motor_decel1` .. `3`, `motor_accel1_ws`, `motor_engine_ws`, `motor_decel1_ws`, `Motor_flying2`, `Motor_flying_end2`, `car_boost`, `car_boost_end`, `car_flying`, `car_landing`, `car_break`, `car_cdt_*`, `car_surf_*`, `car_hit_*`), wartość to nazwa pliku bez rozszerzenia w folderze `Sound` moda (`Sound/mycar_accel.wav`). Brakujący plik trafia do dziennika i gra własny dźwięk gry. Karoseria bez ustawień dźwięku brzmi jak jej samochód. Używa ich tylko samochód gracza (przeciwnicy dzielą wspólne dźwięki AI). Silnik nie zmienia wysokości tonu: gra wchodzi w nagranie `motor_accel1` w 0 / 1,38 / 3,35 / 6,81 s według zakresu prędkości, więc zamiennik powinien narastać tak samo.
- Każde wywołanie zwraca `true`; samochód / nadwozie o tym samym `id` jest zastępowane. Najwyżej 16 samochodów,
  48 nadwozi, 1024 malowań (dla jednego auta lub nadwozia wyświetlanych jest najwyżej 256).

## 6c. Garaż (1.15)

Samochód albo nadwozie zarejestrowane z **`price`** (ceną) garaż sprzedaje jak własne samochody gry: gracz kupuje je
za pieniądze profilu, tam kupuje i montuje poziomy dopalacza / silnika / opon, przyciskiem *Next skin* zmienia
malowania i może je też sprzedać (za 90 % cen, jak płaci garaż gry). Jego opis widać obok podglądu.

```lua
rc.registerBody{id = "mybody", name = {en = "My body", hu = "A karosszériám"}, car = "Overkill",
                file = "RCCarsDB/mybody.sb", model = "MyBody", skin = "mybody_sk", paints = 3,
                description = {en = "4WD, heavy load\nChassis: Road Rage RR", hu = "4WD, nagy teherbírás"},
                price = 1500,                                 -- cena w garażu
                upgrades = {booster = {90}, engine = {225, 590}, tires = {175, 390, 925}},
                upgradeText = {engine = {"Acceleration: +10%", {en = "Acceleration: +20%", hu = "Gyorsulás: +20%"}}}}
```

- `price`: ile kosztuje (0 .. 100000000). Bez `price` samochód / nadwozie zostaje jak przed 1.15: za darmo razem z
  samochodem bazowym, z jego ulepszeniami.
- `upgrades`: poziomy każdej części sprzedawane w garażu i ich ceny: `booster`, `engine` i `tires`, każdy lista do
  trzech cen (poziom 1, 2, 3). Mniej cen: tylko te poziomy (resztę strona pokazuje jako *Niedostępne*, „Tego
  ulepszenia nie można zamontować w tym aucie"); `{}`: tej części nie ma (jej zakładka zostaje wyłączona); liczba
  `n`: `n` poziomów w cenach samochodu bazowego; część niewymieniona: trzy poziomy i ceny samochodu bazowego (garaż
  gry wycenia opony według tabeli rezonatora, tak samo ta wartość domyślna).
- `upgradeText`: opisy poziomów na stronach ulepszeń; `booster` / `engine` / `tires`, każdy lista do trzech tekstów
  (napis albo tabela języków); poziom bez opisu pokazuje własny tekst części z gry. Nazwa i obrazek części są
  samochodu bazowego.
- `description` (1.6, może go mieć każdy dodany samochód / nadwozie) jest pokazywany w garażu. Nazwy i teksty są w
  UTF-8.
- Dodanym samochodem albo nadwoziem sprzedawanym w garażu można jechać w Szybkim wyścigu i w mistrzostwach tylko
  wtedy, gdy gracz go **kupił** (inaczej strona Szybkiego wyścigu pisze *Niedostępny*, a przycisk wyścigu zostaje
  wyłączony, jak przy samochodach gry). Mistrzostwa jeżdżą nim, gdy jest samochodem wybranym w garażu. Wywołanie
  `rc.startRace{car = ...}` ze skryptu może nim jechać także bez zakupu (niekupiony jedzie bez ulepszeń). Wyścig z
  duchem nie wymaga posiadania, tak jak przy samochodach gry.
- Wyścig bierze ulepszenia i malowanie z własnego wpisu samochodu / nadwozia, nigdy z wpisu samochodu bazowego.
- To, co profil z nich kupił, jest trzymane osobno od własnego pliku `.scp` profilu (jego format zostaje formatem
  oryginalnej gry), w `Saves\ModCars\<profil>.ini`: sekcja `[id]` z kluczami `owned`, `booster`, `engine`,
  `tires` i `paint`. W `.scp` zmieniają się tylko pieniądze profilu, jak przy zakupach samej gry. Wpisy moda, który
  nie jest teraz wczytany, zostają, więc po jego powrocie wszystko znowu jest na miejscu. Nowe mistrzostwa (albo
  nowy profil) je zapominają; usunięcie profilu usuwa też jego plik.
- `RcCarsRe.ini` `[Modern]` `ModGarage=0` wyłącza to wszystko: wtedy każdy dodany samochód i nadwozie znowu są za
  darmo razem z samochodem bazowym (wpisy zostają w plikach).

## 6b. Pozycje menu głównego, start wyścigu, potrącone przedmioty (1.9)

```lua
rc.registerMenu{id = "tutorial", name = {en = "Tutorial", hu = "Oktató"}, onSelect = function()
  rc.startRace{track = "beach_1", car = "Buggy", laps = 3, mode = "my_mode"}
end}

function onObjectHit(car, name)            -- a car knocked a can, a ball, a bottle ...
  rc.log(rc.carName(car) .. " hit " .. name)
end
```

| Funkcja | Opis |
|---|---|
| `rc.registerMenu{id =, name =, onSelect =}` | dodaje przycisk do menu głównego, między Mods a Credits. `name` to tekst lub tabela językowa; `onSelect` uruchamia się po naciśnięciu przycisku. W menu jest miejsce łącznie na dwa takie przyciski (dla wszystkich modów); trzeci jest pomijany z ostrzeżeniem, a wywołanie zwraca `false`. Gdy jest pozycja, przyciski menu są nieco bliżej siebie |
| `rc.startRace{track =, car =, laps =, mode =, paint =}` | uruchamia Szybki wyścig z menu. `track`: jedna z dziesięciu tras gry (`"beach_1"` .. `"country_4"`, wyświetlana nazwa lub 1 .. 10); `car`: 1 .. 3, `"Overkill"` / `"Buggy"` / `"Warhammer"` albo identyfikator dodanego samochodu lub karoserii (domyślnie: samochód gracza); `laps`: liczba okrążeń; `mode`: identyfikator trybu zarejestrowanego przez `rc.registerMode` (domyślnie: zwykły wyścig). Zwraca `true`, gdy start trafił do kolejki (następuje w ciągu sekundy), w przeciwnym razie `false` i powód (trwa wyścig, gra sieciowa, nie wybrano gracza) (1.14) `paint`: lakier samochodu / karoserii, od 1, tak jak liczy go wybór skórki Szybkiego wyścigu (domyślnie: wybór gracza). |
| `rc.leaveRace()` | (1.14) opuszcza wyścig tak jak *Wyjście* w menu pauzy (nic nie jest zapisywane), na początku następnej klatki; potem wraca menu (`onMenu`). Tylko wyścigi jednego gracza; `false`, gdy nie w takim wyścigu |
| `rc.addSpin(car, x, y, z)` | zmienia prędkość kątową samochodu o tę wartość (rad/s wokół osi świata), np. żeby gracz mógł obracać samochód w powietrzu. Tylko dla samochodu z własną fizyką (samochody graczy), nie w wyścigu sieciowym; zwraca `true`, gdy wykonano |

### Dodane trasy (1.10)

```lua
rc.registerTrack{id = "tutorial", name = {en = "Tutorial", hu = "Oktatópálya"},
  description = {en = "Learn to drive.", hu = "Tanulj meg vezetni."},
  level = "tutorial",                    -- RCCarsDB/tutorial.sb of the mod
  picture = "tutorial_pic",              -- the selection picture on the Quick race page
  loading = "tutorial_load",             -- the loading screen's big picture
  shots = {"tutorial_s1", "tutorial_s2"},  -- up to four more small pictures of the loading screen
  ai = "tutorial_ai.ini"}                -- Scripts/tutorial_ai.ini of the mod: the opponents
```

`rc.registerTrack` dodaje trasę moda do strony Szybkiego wyścigu, po dziesięciu trasach gry (od API 1.18 dowolnie wiele dodanych tras; wcześniej najwyżej 24, przed API 1.14: 8). Wszystko, co wskazuje, jest w formatach samej gry, w folderach moda:

- `level`: baza poziomu `RCCarsDB/<level>.sb`, zbudowana jak poziomy gry (folder `Checkpoints` ze znacznikami `cp_1` .. `cp_8`, instancja `Player` i tak dalej).
- `picture`: tekstura pokazywana przy wyborze trasy (w folderze `Textures` moda). `loading`: duży obraz ekranu ładowania; `shots`: do czterech kolejnych małych obrazów ekranu ładowania. W miejscu pominiętych pokazywany jest `picture`; bez `picture` używane są obrazy pierwszej trasy gry.
- `ai`: opis przeciwników w folderze `Scripts` moda, napisany jak `Scripts/AIlayouts.ini` gry: sekcje `AIPlayer<n>` i jedna sekcja `AIRace1` z kluczami `PlayerPath`, `AI<n>Path` (nagrane przejazdy w `CarProfiles/`), `AI<n>Car`, `AI<n>Ref`, `AI<n>Races` i innymi. Bez `ai` na trasie nie ma przeciwników, a gracz startuje przy instancji `Player` poziomu.
- `name`, `description`: tekst lub tabela językowa.
- `map` (1.14): mapa ekranu wyścigu, `{picture = "<tekstura>", points = {{x, z, u, v}, {x, z, u, v}, {x, z, u, v}}}`: obraz w folderze `Textures` moda (512 x 512 jak własne `trackmap_<n>` gry; wyścig pokazuje jego wycinek wokół auta) i trzy miejsca poziomu (x, z w metrach) z ich miejscami na obrazie (u, v: 0 .. 1 od lewego górnego rogu). Trzy punkty tworzą odwzorowanie afiniczne, więc nie mogą leżeć na jednej prostej. Bez `map` wyścig nie pokazuje mapy.
- (1.14) Nazwy tekstur `picture`, `loading`, `shots` i `map.picture` mogą wskazywać podfolder w `Textures` moda: `"maps\cuba_pic"` (lub `"maps/cuba_pic"`) to `Textures/maps/cuba_pic.png`.

`rc.startRace{track = "<id>"}` uruchamia dodaną trasę po jej identyfikatorze. Dodanych tras nie ma w Mistrzostwach ani na stronach gry wieloosobowej (Wyścig z duchem oferuje je od 2026-12-10, duchy Multicar trafiają do `Saves\GhostRecords\Mods\<id>\`); nie są dla nich prowadzone rekordy ani statystyki.

### Modele moda (1.11)

```lua
rc.registerModel("MyCan", "RCCarsDB\\my_props.sb")
```

`rc.registerModel(name, file)` informuje grę, że model `name` znajduje się we własnym pliku bazy danych moda. Poziom może go wtedy użyć jako prototypu swoich instancji: to przedmioty dodanej trasy (puszki, piłki i tak dalej, zbudowane jak modele z `stone.sb` gry, ze skryptem i kanałem dźwiękowym). Nazwa nie może być nazwą modelu samej gry; ścieżka pliku jest względna, tak jak mody podają swoje pliki.

## 6d. Pogody (1.20)

Gra nie ma własnej pogody: wiersz Pogoda na stronie Quick race i w lobby sieciowym pokazuje **Domyślną** (pogodę
samej trasy) i pogody zarejestrowane przez mody; bez takiego moda wiersza Pogoda nie ma. Poniższy przykład rejestruje
jedną.

```lua
function onLoad()
  rc.registerWeather{
    id = "drizzle",
    name = { en = "Drizzle", hu = "Szitálás" },
    rain = { drops = 300, fall = 6, carSplashes = 20, volume = -9, sound = "weather_rain" },
    sky = { keep = 0.5, dark = 0.85 },
    fog = { color = 0x8a9096, blend = 0.4, density = 0.003 },
    veil = { color = 0x2a313a, alpha = 30, byRain = true },
    overcast = true,
    grip = 0.92,
  }
end
```

`rc.registerWeather{...}` (wywołuj z `onLoad`) dodaje wartość do wiersza po zarejestrowanych wcześniej (w
kolejności modów, potem wywołań); znany identyfikator zastępuje tę pogodę. Zwraca wartość wiersza. Najwyżej 15 pogód.
Każda część jest opcjonalna; pogoda ma tylko te efekty, które podaje:

| Klucz | Znaczenie |
|---|---|
| `id` | litery, cyfry, `_ . -` (do 31), nie `"default"`; zwraca go `rc.weather()`, a wyścig sieciowy znajduje po nim pogodę hosta |
| `name` | tekst lub tabela języków (`en`, `hu`, `ru`, `pl`) |
| `rain` | deszcz z PS2: `drops` (najwyżej tyle żywych na widok, 1 .. 1400; 700), `fall` (m/s, 7,5), `full` (true: zawsze z pełną siłą; false: narasta i ustaje w 60-sekundowej fali), `carSplashes` (rozbryzgi na sekundę na każdym bliskim aucie przy pełnej sile, 50), `volume` (dB pętli deszczu, -5), `sound` (pętla: `sounds/<sound>.wav/.ogg/.mp3/.au` dowolnego włączonego moda; brak: wygenerowana) |
| `lightning` | `min`, `max` (sekundy między błyskawicami, 5 .. 14), `thunder` = nazwa dźwięku lub do 4 (jedna losowo; brak: wygenerowany grzmot). W wyścigu sieciowym błyskawice hosta docierają do klientów |
| `textureSuffix` | zamiast tekstury brana jest `"<tekstura><przyrostek>"`, jeśli mod ją ma (`"_rain"`: deszczowe niebo tras z PS2) |
| `sky` | obrazy nieba i chmur trasy szarzeją przy wczytaniu: `keep` (zachowany kolor, 0 .. 1), `dark` (jasność) |
| `fog` | `color` (0xRRGGBB lub `{r, g, b}`), `blend` (kolor mgły trasy przesuwa się o tyle ku niemu, 0 .. 1), `density` (dodawana do gęstości trasy) |
| `veil` | kolor nad obrazem: `color`, `alpha` (0 .. 255), `byRain` (ciemniejszy, gdy deszcz rośnie) |
| `overcast` | true: bez tarczy słońca i odblasku, miękkie cienie pochmurnego dnia |
| `grip` | mnożnik przyczepności opon (przy `[Modern] WeatherGrip=1`) |
| `hideNpcs` | true: bez ludzi i zwierząt na trasie (przy `[Modern] WeatherNpcs=0`); auta na drogach jeżdżą dalej |
| `lamps` | świecą reflektory, tylne i dachowe lampy aut, ich szkła i tekstury emisyjne (także aut na drogach): `moon` (true: księżyc i gwiazdy nocy zamiast słońca), `light` = `{r, g, b}` zachowane własne światło powierzchni (0 .. 1; noc 0,30 0,34 0,47, burza 0,80 0,82 0,88) |
| `snow` | padający śnieg i biała pokrywa na powierzchniach trasy zwróconych w górę (i na roślinach): `flakes` (na widok, 0 .. 4000; 2400), `cover` (na starcie, 0 .. 1), `coverMax` i `coverTime` (rośnie do coverMax w tyle sekund), `grip` (na śniegu, przy WeatherGrip), `spin` (m/s, poniżej których koło buksuje przy ruszaniu; na sucho 4), `tracks` (true: każda powierzchnia zachowuje ślady wszystkich czterech kół), `dust` (kolor lub true: koła wzbijają taki pył na każdej powierzchni) |
| `ice` | woda trasy zamarza: płaska, blada, bez fal i dźwięków wody, i utrzymuje auta: `grip` (na lodzie, zawsze; 0,25), `spin` (16) |

Pogoda wyścigu to wybór strony Quick race (w wyścigu sieciowym: hosta); `rc.weather()` zwraca jej wartość
wiersza i identyfikator. W wyścigu sieciowym każdy gracz potrzebuje moda rejestrującego identyfikator pogody hosta;
klient bez niego ściga się w pogodzie Domyślnej.

## 7. Ograniczenia piaskownicy

- Dostępne: podstawowe funkcje Lua, `table`, `string`, `math`, `utf8`, `coroutine` oraz `os.clock`, `os.time`,
  `os.date`.
- Niedostępne: `io`, reszta `os`, `require`, `dofile`, `loadfile`, `debug`, `package`, `string.dump`.
- `load` przyjmuje tylko fragmenty tekstowe (ciąg; bez fragmentów binarnych).
- `collectgarbage` przyjmuje tylko `"count"`.
- Pamięć: 64 MB na mod.
- Czas: `LuaBudget` instrukcji Lua na wywołanie zdarzenia. Długiej pracy wewnątrz jednego wywołania biblioteki (np.
  ogromne `string.rep` albo złożony wzorzec) licznik instrukcji nie mierzy; pisz proste skrypty.
- Skrypty nigdy nie zapisują plików gry, plików modów ani zapisów graczy; zapisywane są tylko pliki ustawień i
  statystyk moda.

## 8. Obsługa błędów

- Błąd ładowania, błąd wykonania lub przekroczony budżet przerywa tylko to wywołanie. Gra działa dalej.
- Każdy błąd trafia do `game_dbg.log` jako `Lua [mod] co: plik:wiersz: komunikat` (ze śladem stosu).
- Po 5 błędach skrypty moda są wyłączane („mod scripts disabled after repeated errors”). Popraw skrypt i naciśnij
  Zastosuj na ekranie Mody (albo zapisz plik w trybie dewelopera, zob. niżej).
- Gdy wywołanie zużyło ponad 80 % budżetu, pojawia się jedno ostrzeżenie.

## 9. Tryb dewelopera (`RcCarsRe.exe -dev`)

- Błędy i ostrzeżenia widać w oknie konsoli: wiersze błędów są czerwone, ostrzeżeń żółte (zarówno Lua, jak i gry);
  błędy pojawiają się też na czerwonym pasku w grze.
- Polecenie konsoli `lua` wypisuje mody ze skryptami; `lua <kod>` uruchamia kod w stanie ostatnio załadowanego moda,
  `lua <mod> <kod>` w stanie tego moda, i wypisuje wyniki (działa też wyrażenie, np. `lua rc.race().state`).
- Szybkie przeładowanie: pliki `.lua` modów-folderów są sprawdzane co sekundę; gdy któryś się zmieni, skrypty tego
  moda są ładowane ponownie (mody zip: Zastosuj). Przeładowanie kończy też wszystkie zastąpienia kamery, pogody i
  paska świetlnego.

## 10. Przykłady

`docs/modding/examples/` zawiera cztery kompletne mody. Skopiuj folder do `mods\` obok `RcCarsRe.exe`:

- `laptime_hud`: czas wyścigu gracza 1 (ten sam co zegar HUD), bieżące, ostatnie i najlepsze okrążenie w ramce, w
  formacie czasu gry; opcje: najlepsze okrążenie, rozmiar, róg.
- `checkpoint_sound`: przy każdym punkcie kontrolnym gracza 1 odtwarza własny `sounds\ding.wav` moda i wyświetla
  jego numer.
- `drift_air`: gdy samochód gracza 1 ląduje po skoku, pokazuje czas w powietrzu, daje krótką wibrację i błysk paska
  świetlnego oraz zapamiętuje przez `rc.stats` najlepszy czas w powietrzu dla każdej trasy i liczbę skoków.
- `photo_mode`: tryb fotograficzny (P lub przycisk Back / Share / Create pada): wyścig wstrzymany, HUD ukryty, swobodna kamera, F12 / A zdjęcie, rc.stats je liczy (API 1.2).
- `zombies`: tryb gry (API 1.4): berek / zarażanie przeciw SI, zob. „Tryby gry”.
- `zz_optstest`: test strony Ustawień: 25 opcji (suwaki, przełączniki, wybory) na stronie dłuższej niż
  ekran (pasek przewijania, kółko, PgUp / PgDn); zapisuje każdą zmianę w logu (`onOptionChanged`) i czyta
  wartości przez `rc.setting`. Punkt wyjścia dla własnych opcji moda.
- `custom_track`: własna trasa zrobiona w Blenderze (płaski teren, punkty kontrolne, start, przeciwnik SI, niebo
  HDRI) i poradnik, jak ją zrobić dodatkiem RC Cars Track Editor; jej README mówi, jak ją zbudować.

Minimalny skrypt:

```lua
function onLap(car, lap, t)
  local p = rc.player(1)
  if p and p.index == car then rc.log("lap " .. lap .. ": " .. rc.formatTime(t)) end
end

function onLand(car, air)
  local p = rc.player(1)
  if p and p.index == car and air > 0.5 then
    rc.rumble(0.6, 0.2)
    rc.stats.add("jumps")
  end
end

function onFrame(dt)
  if rc.race().state == "racing" then
    rc.hudText(400, 20, "Hello from Lua", 0xffffff40, 1, "center")
  end
end
```

## 11. Rozwiązywanie problemów

| Problem | Sprawdź |
|---|---|
| Nic się nie dzieje | `LuaScripts=1` i `Mods=1` w `RcCarsRe.ini`; mod jest włączony na ekranie Mody; plik leży w katalogu głównym moda lub w `scripts\`; `game_dbg.log` zawiera `Lua [mod]: ... loaded` |
| „mod scripts disabled after repeated errors” | przeczytaj pierwsze wiersze błędów `Lua [mod]` w `game_dbg.log`, popraw skrypt, naciśnij Zastosuj |
| „instruction budget exceeded” | zdarzenie wykonało naraz za dużo pracy; rozłóż ją na klatki albo zwiększ `LuaBudget` |
| Element HUD niewidoczny | wywołania HUD działają tylko przez jedną klatkę: wywołuj je z `onFrame`; sprawdź bajt alfa koloru (`0xFF......` jest nieprzezroczysty) |
| „texture ... not found” / „sound ... not found” (żółte) | nazwa i folder pliku w modzie; obrazy PNG, DDS lub CSI; dźwięki WAV, OGG, MP3 lub AU |
| W tekście pojawia się `?` | zapisz skrypt w UTF-8; czcionka gry ma tylko znaki strony kodowej swojego języka |
| Czas 1. okrążenia jest mniejszy niż zegar HUD | jak w grze, czasy okrążeń liczą się od linii startu/mety; czas wyścigu to `rc.race().time` |
| Kamera się nie zmienia | tylko w wyścigu, tylko widok gracza 1, nie w VR |
| Brak wibracji / paska świetlnego | pad musi być podłączony; `Rumble`, `LightBar`, `AdaptiveTriggers` w `RcCarsRe.ini`; wibracja i spusty działają tylko podczas jazdy w wyścigu |
| Błędy w konsoli -dev | wiersze błędów są czerwone, ostrzeżeń żółte; te same wiersze są w `game_dbg.log` |
