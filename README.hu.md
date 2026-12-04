# RcCarsRe

[English](README.md) | **Magyar** | [Русский](README.ru.md) | [Polski](README.pl.md)

Az RcCarsRe egy rajongói projekt, amely a 2003-as **RC Cars** (Creat Studio) PC-s játék futtatható állományát
építi újra visszafejtett C forrásból, hogy a játék a mai rendszereken is fusson és módosítható legyen.

![RcCarsRe: gyors verseny az első tengerparti pályán](docs/preview.webp)

*Gyors verseny az újraépített exében 2560 x 1440-ben, bekapcsolt valós idejű árnyékkal és tükröződéssel.*

> Ez a tároló ezt a leírást és a dokumentációt tartalmazza; az **exe Windowsos változata** a [Releases](https://github.com/FrankHUN88453/RcCarsRe/releases/latest) oldalon van.
> Forráskód nincs közzétéve, és az eredeti játék semmilyen része nem kerül ide soha.

## Letöltés és telepítés (Windows)

1. Töltsd le az `RcCarsRe.exe` és az `openxr_loader.dll` fájlt a legújabb [kiadásból](https://github.com/FrankHUN88453/RcCarsRe/releases/latest) (a DLL csak a VR-hez kell, nélküle is elindul a játék).
2. Másold őket az RC Cars mappájába, az eredeti `RCCARS.exe` mellé (DVD-s telepítés vagy a Steames kiadás).
   Az exe ennek a mappának a játékadatait használja; telepített játék nélkül nem működik.
3. Indítsd el az `RcCarsRe.exe`-t. Első indításkor maga mellé írja az `RcCarsRe.ini`-t, benne minden beállítással és
   értékeivel. (Más mappából is indítható: `-gamedir "<a játék mappája>"`.)

Windows 10 / 11, 64 bites, Direct3D 11-et tudó videokártya. Az exe nincs digitálisan aláírva, ezért a Windows SmartScreen
figyelmeztethet ismeretlen kiadóra. Ellenőrzőösszegek: a kiadás `SHA256SUMS.txt` fájlja; a felhasznált
külső könyvtárak és licenceik: a kiadás `THIRD_PARTY_LICENSES.txt` fájlja. Az eredeti
`RCCARS.exe` és a mentéseid érintetlenek maradnak; a két exe egymás mellett is használható.

## Mi ez

- Egy új `RcCarsRe.exe`, amely C nyelven készül az eredeti játék dokumentált viselkedése alapján.
- A játék egy telepített, jogtisztán birtokolt példányának adatfájljait használja (a DVD-s vagy a Steames
  kiadásét). Enélkül nem működik.
- A cél az eredetihez hű viselkedés. Az alapvető rutinokat egy tesztkörnyezet bitre pontosan összeveti az eredeti
  függvényeivel.
- A modern változtatások nem kötelezők, az `RcCarsRe.ini` fájlban kapcsolhatók; a fájl elején minden opció és
  annak lehetséges értékei fel vannak sorolva.

## Modern beállítások

- Direct3D 11 megjelenítő, amely az eredeti Direct3D 8 hívásait emulálja
- Natív felbontás, keret nélküli ablak, szélesvásznú látószög, a kezelőfelület és a HUD méretezése
- Élsimítás (MSAA / FXAA), anizotróp szűrés, legjobb textúraminőség
- Valós idejű árnyék (kaszkádos árnyéktérképek) az eredeti folt-árnyékok helyett
- Valós idejű tükröződés az autókon és szebb tenger (tükörkép, nézőszögtől függő átlátszóság, átlátszó sekély víz)
- Képkockasebesség-korlát és VSync beállítások (nincs 64 fps-es plafon), FPS-számláló
- HD menübetűtípus, HUD-javítások szélesvásznú képernyőre
- Képtérbeli környezeti takarás (SSAO), valós idejű pontfények a lámpáknál és lámpásoknál
- 1280 x 800 (Steam Deck) és bármilyen más felbontás; a menük és a HUD az ablakkal méreteződnek
- Xbox, PlayStation 4 és DualSense kontrollerek: rezgés, DualSense adaptív ravaszok, a verseny GPS-nyilát követő
  fénycsík (a menükben sárga), a lövések érezhetők a DualSense haptikáján; kilépéskor a kontroller
  visszaáll
- Osztott képernyő két játékosnak (billentyűzet és egér vagy két kontroller), egérrel irányított kamera
- VR OpenXR-en keresztül (SteamVR és mások), Discord-állapot négy nyelven
- Időjárás a Quick race-ben és a hálózati versenyeken (a host állítja be): a pálya sajátja, derült, eső, vihar, köd
  vagy éjszaka holddal, csillagokkal és az autók lámpáival; emissziós textúrák az autóra festett lámpákhoz

## Többjátékos mód

Legfeljebb hat játékos LAN-on, közvetlen IP-címmel vagy Discord-meghívással, saját UDP hálózati kóddal (nincs
DirectPlay, az eredeti exe-vel nem játszható együtt). A host UPnP-vel nyit portot, ha a router engedi. A lobbyban és
a versenyben is van chat, a hostnak szerverparancsai (kick, ban, say, pálya és körszám) vannak, és lehet szavazni.
Teszteléshez két példány is futhat egy gépen. Hogyan működik:
[English](docs/MULTIPLAYER.md) | [Magyar](docs/MULTIPLAYER.hu.md) | [Русский](docs/MULTIPLAYER.ru.md) | [Polski](docs/MULTIPLAYER.pl.md).

## Modok

A játék fájljai lecserélhetők az exe melletti `mods` mappából: mappák vagy zip archívumok, textúrák CSI, PNG vagy DDS,
hangok és zene AU, WAV, MP3 vagy OGG formátumban, méretkorlát nélkül. A Modok menüben sorba rendezhetők, ki- és
bekapcsolhatók, és a változás újraindítás nélkül érvényesül. Hogyan működik:
[English](docs/MODDING.md) | [Magyar](docs/MODDING.hu.md) | [Русский](docs/MODDING.ru.md) | [Polski](docs/MODDING.pl.md).

## Lua szkriptek a modokban

A modok kis, homokozóban futó Lua szkripteket hozhatnak: HUD szövegek és képek, hangok, kör- és
ellenőrzőpont-események, és egy beállítási oldal a Modok menüben. A szkriptek csak helyben hatnak (HUD, hang,
napló); a versenyt és a játék fájljait nem változtathatják meg. Dokumentáció a teljes API-val és példamodokkal (események, kamera, köd, nap és víz, rezgés és fénycsík, saját statisztika, fotó mód,
és a **Zombik**, egy teljesen új játékmód csak az API-ból: az új módok a Quick race Mode sorában jelennek meg):
[English](docs/modding/LUA_SCRIPTING.en.md) | [Magyar](docs/modding/LUA_SCRIPTING.hu.md) |
[Русский](docs/modding/LUA_SCRIPTING.ru.md) | [Polski](docs/modding/LUA_SCRIPTING.pl.md).
A Lua 5.4 az MIT-licenc alapján szerepel ([LUA_LICENSE.txt](docs/modding/LUA_LICENSE.txt)).

**RC Cars és Smash Cars (PS2).** Miben tér el a PC-s játék és a PlayStation 2-es változata (autók, fizika, hajtóművek, légi trükkök, hangok, pályák); mindez akkor derült ki, amikor a PS2-es autók és az oktatópálya modként átkerültek az újraépített játékba:
[English](docs/PS2_DIFFERENCES.md) | [Magyar](docs/PS2_DIFFERENCES.hu.md) | [Русский](docs/PS2_DIFFERENCES.ru.md) | [Polski](docs/PS2_DIFFERENCES.pl.md).

## Állapot

A munka folyamatban van. A gyors verseny és a bajnokság elejétől a végéig lejátszható, a hálózati verseny működik
LAN-on, közvetlen IP-vel és az interneten át (UPnP vagy továbbított port, Discord-meghívás), a host világát mindenki
látja; a garázsban vásárlás még nem kész.

| Terület | Állapot |
|---|---|
| Intró, főmenü, Options, Quick race képernyők | működik |
| Zene, a kezelőfelület és a verseny hangjai | működik |
| Pályabetöltés és -megjelenítés, tenger, parti hab, patakok, vízesések | működik |
| A játékos autójának fizikája: ütközés, felfüggesztés, gumik, motor, kormányzás, antenna | működik |
| Gépi ellenfelek | működik (az eredeti útvonalválasztásuk folyamatban) |
| Verseny: visszaszámlálás, körök, ellenőrzőpontok, helyezések, HUD, térkép, versenyzőlista, eredménytábla | működik |
| Tárgyak fizikával, emberek, sirályok, rákok, kutyák, forgalom, őrök, pókok, keselyűk | működik, finomítás alatt |
| Autóeffektek: keréknyom, por, kipufogófüst, koszolódás, vízfröccsenés | működik |
| Köd, szünetmenü | működik |
| Az őrök és a páncélautó lövése | folyamatban |
| Bajnokság pénzdíjakkal, játékosprofilok, mentés az eredeti formátumban | működik |
| Garázs | a képernyők működnek, a vásárlás folyamatban |
| Osztott képernyő két játékosnak; Xbox, PlayStation 4 és DualSense kontrollerek rezgéssel | működik |
| VR (OpenXR), Discord-állapot | működik |
| Hálózati többjátékos mód: LAN, közvetlen IP, Discord-meghívás, UPnP, chat, szerverparancsok és szavazás | működik (a host forgalma, emberei, kutyái, őrei, rákjai, tárgyai és lövései szinkronban) |
| Modtámogatás (`mods` mappa, Modok menü, Lua szkriptek) | működik |

## Amit ez a tároló nem fog tartalmazni

- Az eredeti játék futtatható állományát, könyvtárait, pályáit, modelljeit, textúráit, hangjait vagy bármely más
  tartalmát
- Másolásvédelem megkerülésére szolgáló eszközöket vagy csalásokat
- Az újraépített játékhoz átalakított PS2-es autókat és a PS2-es oktatópályát (ezek egy saját lemezből készültek)

## Jogi tudnivalók

Az RC Cars, valamint a hozzá tartozó nevek és tartalmak a jogtulajdonosaik tulajdonát képezik. Ez egy nem
hivatalos, nem kereskedelmi projekt, amely nem áll kapcsolatban velük, és amelyet nem ők támogatnak. A
használatához saját, jogszerűen megszerzett játékpéldány szükséges. Az előnézeti kép az újraépített exét mutatja
az eredeti játék adataival futás közben.

## Nyelvek

Ez a leírás angolul, magyarul, oroszul és lengyelül érhető el. Az angol változat a mérvadó.
