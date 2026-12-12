<a href="https://www.buymeacoffee.com/michalsara" target="_blank"><img src="https://cdn.buymeacoffee.com/buttons/v2/default-red.png" alt="Buy Me A Coffee" style="height: 60px !important;width: 217px !important;" ></a>

# Mikesh's Game of Life 3D

[English](README.md) | Česky

Skutečný trojrozměrný buněčný automat v sci-fi laboratoři. Napsaný v C++17 s knihovnou [raylib](https://www.raylib.com/) a vlastními GLSL shadery.

![Mikesh's Game of Life 3D](screenshot.jpg)

## Přehled

[Hra života](https://cs.wikipedia.org/wiki/Hra_života) je buněčný automat, který v roce 1970 vymyslel britský matematik John Horton Conway. Tahle hra ho přenáší do tří rozměrů: hrací plocha je krychle buněk, každá buňka má 26 sousedů (nebo 6) a pravidla určují, které buňky se narodí, které přežijí a které zemřou.

Pravidla mají více stavů (typ „Generations“): umírající buňka nezmizí hned, ale několik generací pohasíná. Živé buňky svítí azurově, umírající přecházejí z oranžové přes purpurovou do tmavě modré a jejich světlo osvětluje laboratoř kolem.

## Funkce

- **3D buněčný automat** od 16³ do 256³ buněk. Simulace běží na pozadí na všech jádrech procesoru, takže obraz zůstává plynulý i s miliony buněk.
- **Klasická 2D hra** jako druhý režim: jedna vrstva buněk viděná shora, s vlastními 14 presety (Conway's Life, HighLife, Brian's Brain, ...).
- **Vícestavová pravidla** v zápisu `přežití/zrození/stavy/okolí`, 16 presetů pro krychli a editor pravidel za běhu.
- **Zářící neonové buňky** s plynulými přechody: nové buňky rostou, umírající se zmenšují a barvy se mezi generacemi prolínají.
- **Laboratoř osvětlená buňkami**: HDR vykreslování, bloom, tone mapping AgX, zrcadlení v podlaze, objemová mlha a voxelové ambient occlusion.
- **Pohled dovnitř**: rentgen, řez, který krychli rozřízne nebo ukáže jednu vrstvu v libovolné ose, filtr živých a umírajících buněk, mřížka po hranicích buněk.
- **Kreslení buněk myší** přímo ve 3D.
- **Tři kamery**: orbit, volný let a filmový průlet, k tomu navigační krychle pro rychlé pohledy.
- **Ovládací panel** na všechno: každé nastavení jde uložit do `config.ini` a každou záložku jde vrátit na výchozí hodnoty.

| Řez krychlí | Rentgen |
| --- | --- |
| ![Řez](docs/section.jpg) | ![Rentgen](docs/xray.jpg) |

![Ovládací panel](docs/panel.jpg)

## Pravidla

Pravidlo se zapisuje jako `přežití/zrození/stavy/okolí`, například `4/4/5/M`:

| Část | Význam |
| --- | --- |
| přežití | Počty živých sousedů, se kterými živá buňka zůstane živá. Lze zadat seznam i rozsahy: `2,6,9` nebo `4-7`. |
| zrození | Počty živých sousedů, se kterými se mrtvá buňka stane živou. |
| stavy | `2` je klasické živá / mrtvá. Při více stavech projde živá buňka, která nepřežije, `stavy - 2` umírajícími stavy, než je mrtvá. Za sousedy se počítají jen živé buňky. |
| okolí | `M` (Moore) počítá všech 26 okolních buněk, `N` (von Neumann) jen 6 sousedů přes stěny. Ve 2D hře je to 8 a 4. |

Vestavěné presety krychle (každý má k sobě vhodné náhodné vyplnění):

| Preset | Pravidlo |
| --- | --- |
| 445 | `4/4/5/M` |
| Amoeba | `9-26/5-7,12-13,15/5/M` |
| Architecture | `4-6/3/2/M` |
| Builder | `2,6,9/4,6,8-9/10/M` |
| Clouds | `13-26/13-14,17-19/2/M` |
| Coral | `5-8/6-7,9,12/4/M` |
| Crystal Growth | `0-6/1,3/2/N` |
| Diamond Growth | `5-6/1-3/7/N` |
| Expanding Shell | `6,7-9,11,13,15-16,18/6-10,13-14,16,18-19,22-25/5/M` |
| Life 3D (B5/S45) | `4-5/5/2/M` |
| Pulse Waves | `3/1-3/10/M` |
| Pyroclastic | `4-7/6-8/10/M` |
| Shells | `3,5,7,9,11,15,17,19,21,23-24,26/3,6,8-9,11,14-17,19,24/7/M` |
| Slow Decay | `1,4,8,11,13-26/13-26/5/M` |
| Stable Structures | `13-26/14-19/2/M` |
| von Neumann Builder | `1-3/1,4-5/5/N` |

Vestavěné presety 2D hry:

| Preset | Pravidlo |
| --- | --- |
| Conway's Life | `2-3/3/2/M` |
| HighLife | `2-3/3,6/2/M` |
| Day & Night | `3-4,6-8/3,6-8/2/M` |
| Seeds | `/2/2/M` |
| Life without Death | `0-8/3/2/M` |
| Maze | `1-5/3/2/M` |
| Coral | `4-8/3/2/M` |
| 2x2 | `1-2,5/3,6/2/M` |
| Diamoeba | `5-8/3,5-8/2/M` |
| Brian's Brain | `/2/3/M` |
| Star Wars | `3-5/2/4/M` |
| Frogs | `1-2/3-4/3/M` |
| Sticks | `3-6/2/6/M` |
| Lava | `1-5/4-8/8/M` |

## Sestavení

Projekt se sestavuje pomocí [premake](https://premake.github.io/), který vygeneruje makefily (nebo řešení pro Visual Studio). Vše potřebné je v repozitáři:

| Složka | Obsah |
| --- | --- |
| `src/` | Zdrojový kód hry |
| `assets/` | Hudba a shadery, po každém sestavení se kopírují vedle spustitelného souboru |
| `build/` | `premake5.lua`, premake pro macOS, Windows a Linux, modul `ecc` pro `compile_commands.json` |
| `build/external/` | [raylib](https://github.com/raysan5/raylib) a [raygui](https://github.com/raysan5/raygui) se stylem „cyber“ (obojí master), premake je stáhne při prvním spuštění |
| `bin/Debug/`, `bin/Release/` | Sestavená hra spolu s `assets/` a `config.ini` |

Požadavky:

- Překladač C++17 s make, nebo Visual Studio 2022 ve Windows.
- Grafická karta s OpenGL 3.3 (na macOS OpenGL 4.1, které má každý Mac).
- Připojení k internetu při prvním spuštění premake (stahuje raylib a raygui).

Konfigurace jsou `debug_x64`, `debug_arm64`, `release_x64` a `release_arm64`. Název spustitelného souboru se odvozuje od názvu složky repozitáře.

### macOS

```sh
cd build
./premake5.osx gmake
cd ..
make config=release_arm64        # Mac s Intelem: config=release_x64
./bin/Release/Mikesh-s-Game-of-Life
```

### Windows (MSYS2)

Nainstaluj [MSYS2](https://www.msys2.org/), otevři terminál UCRT64 a nainstaluj překladač a make:

```sh
pacman -S mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-make
```

Pak sestav a spusť:

```sh
cd build
./premake5.exe gmake
cd ..
mingw32-make config=release_x64
./bin/Release/Mikesh-s-Game-of-Life.exe
```

Release build ve Windows běží bez okna konzole.

### Windows (Visual Studio)

```bat
cd build
premake5.exe vs2022
```

Pak otevři `Mikesh-s-Game-of-Life.sln` ve složce repozitáře.

### Linux

GLFW potřebuje vývojové balíčky X11 a OpenGL, například na Debianu / Ubuntu:

```sh
sudo apt install build-essential libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
cd build
./premake5 gmake
cd ..
make config=release_x64
./bin/Release/Mikesh-s-Game-of-Life
```

### Poznámky

- raylib a raygui se stahují z větví master do `build/external/raylib-master` a `build/external/raygui-master`. Pro novější verzi smaž složku a spusť premake znovu.
- `--graphics=opengl43` (např. `./premake5.osx gmake --graphics=opengl43`) sestaví raylib pro OpenGL 4.3 místo 3.3.
- `./premake5.osx ecc` (nebo `premake5.exe ecc`, `./premake5 ecc`) zapíše `build/compile_commands.json` pro clangd.
- Složka `.vscode` obsahuje úlohy pro sestavení a konfigurace spuštění pro macOS, Windows a Linux. Premake a make spouštějí samy. Debug build stačí i na hraní: kód simulace se vždy překládá s optimalizacemi.
- Hra hledá `assets/` a `config.ini` vedle svého spustitelného souboru, takže ji lze spustit z libovolné složky.

## Ovládání

Ve hře zobrazí tenhle seznam `F1` (nápověda se otevře vedle ovládacího panelu a dá se přetáhnout za titulek) a ovládací panel `Esc`.

| Klávesa | Akce |
| --- | --- |
| `Mezerník` | Spustit / zastavit simulaci |
| `N` | Jedna generace (při pauze) |
| `Enter` | Náhodné vyplnění, při pauze vymazání mřížky |
| `Nahoru` / `Dolů` | Rychlost simulace |
| `[` / `]` | Předchozí / další preset pravidla |
| `2` / `3` | 2D hra / 3D krychle |
| `Levé tlačítko myši` | Přidat buňky (tažením kreslíš v rovině) |
| `Shift` + `levé tlačítko` | Odebrat buňky |
| `V` | Orbit / volný let / filmový průlet |
| `Pravé tlačítko myši` | Rozhlížení / otáčení orbitu |
| `Prostřední tlačítko` | Posun orbitu; kliknutí (bez tažení) udělá z bodu pod myší nový střed otáčení: kamera zůstane na místě a natočí se k němu (ortografický pohled se posune), otáčení a zoom se pak točí kolem něj; dvojklik vrátí pohled doprostřed krychle |
| `Kolečko myši` | Zoom |
| `W` `A` `S` `D`, `E` `Q` | Let, nahoru a dolů (`Shift` rychleji, `Ctrl` pomaleji) |
| `O` | Automatické otáčení (orbit) |
| `H` | Výchozí pohled kamery |
| `P` nebo `Numpad 5` | Perspektivní / ortografický pohled (orbit) |
| `Numpad 1` / `3` / `7` | Pohled zepředu / zprava / shora (`Ctrl` = z opačné strany) |
| `X` | Rentgen |
| `C` | Řez: vypnuto / řez / vrstva |
| `Shift` + `C` | Osa řezu X / Y / Z |
| `,` / `.` nebo `Alt` + `kolečko` | Posun řezu (`Shift` = o 8 buněk) |
| `Tab` | Zobrazit všechny / živé / umírající buňky |
| `Vlevo` / `Vpravo` | Mezera mezi buňkami |
| `F` | Celá obrazovka |
| `M` | Hudba zap. / vyp. |
| `F1` | Nápověda |
| `F2` | Skrýt rozhraní (pro snímky a videa) |
| `Esc` | Ovládací panel |
| `F10` | Konec |

**2D hra.** `2` (nebo *2D GAME* na záložce SIM ovládacího panelu) smáčkne krychli do jedné vodorovné vrstvy buněk ležící na podstavci: klasická Hra života s vlastní sadou pravidel (výchozí Conway's Life, HighLife, Day & Night, Seeds, Brian's Brain, ...) a nejvýš 8 sousedy. Kamera se na ni dívá kolmo shora v ortografickém pohledu a neotáčí se ani neposouvá; kolečko myši přibližuje směrem k myši (po úplném oddálení je vidět celá vrstva). Kreslení buněk funguje jako ve 3D. `3` vrátí krychli. Přepnutí zachová prostřední vodorovnou vrstvu: rovina se vloží doprostřed krychle a naopak. Každý režim si pamatuje svoje pravidlo (`rule` a `rule2D` v config.ini, `mode2D` pro režim).

Ortografický pohled nejde oddálit tak, aby ukázal něco mimo halu (z velké výšky se dívá dovnitř stropem).

Navigační krychle v pravém horním rohu se otáčí s kamerou. Kliknutím na stěnu, hranu nebo roh se podíváš z toho směru, tažením otáčíš pohledem. Tlačítka pod ní vrátí výchozí pohled a přepínají perspektivní a ortografickou projekci.

Když je mřížka prázdná, nové buňky se kreslí do roviny řezu (pokud je řez zobrazený) nebo do prostřední roviny krychle natočené ke kameře. Řez silný jednu buňku proto funguje jako 2D kreslicí vrstva, stejně jako v původní Hře života.

## Ovládací panel

| Záložka | Obsah |
| --- | --- |
| SIM | 3D krychle / 2D hra, start, krok, náhodné vyplnění, vymazání, rychlost, velikost jádra a hustota náhodného vyplnění, velikost mřížky, statistiky |
| RULE | Preset, pravidlo jako text, přepínače počtů sousedů pro přežití / zrození, počet stavů, okolí, propojení protilehlých okrajů |
| VIEW | Režim kamery, automatické otáčení, ortografický pohled, rychlost a inverze myši, filtr buněk, rentgen, řez (režim, osa, poloha, tloušťka vrstvy), mezera mezi buňkami, mřížka buněk (průhlednost, tloušťka čar) |
| GFX | Bloom, expozice, světlo buněk a laboratoře, mlha, rozlišení, odrazy, vyhlazování, plynulé přechody, okno / celá obrazovka, velikost okna, zorné pole, limit FPS, vsync, hudba, intro, použitá grafická karta |

Mřížka buněk kreslí čáry po hranicích buněk na třech stěnách krychle na odvrácené straně od kamery, pod buňkami 2D hry a v rovině řezu. Buňky ji zakrývají, takže je vidět v prázdných místech. Tloušťka čar je v pixelech obrazovky, takže se se vzdáleností nemění.

Ovládací panel je po spuštění hry otevřený (po intru). Dole na každé záložce **SAVE TO CONFIG.INI** uloží nastavení do `config.ini` a **RESET DEFAULTS** vrátí hodnoty dané záložky na výchozí (viz tabulka níže). Reset záložky SIM nechá volbu 3D / 2D a velikost mřížky jen nastaví na posuvníku, svět s ní restartuje až *APPLY*. Reset záložky RULE vybere výchozí pravidlo, jako by bylo zvolené ze seznamu presetů.

## Konfigurační soubor

Nastavení pro start je v souboru `config.ini` vedle spustitelného souboru (`bin/Debug` nebo `bin/Release`). Soubor se vytvoří při prvním spuštění a nové klíče se do něj doplňují samy. `SAVE TO CONFIG.INI` dole v ovládacím panelu do něj zapíše aktuální stav. Hodnoty mimo povolený rozsah se při startu hry ořežou; rozsahy jsou stejné jako u posuvníků v ovládacím panelu. Vše ze souboru jde nastavit i v ovládacím panelu.

| Klíč | Výchozí | Význam |
| --- | --- | --- |
| `width`, `height` | 1600, 900 | Velikost okna (v režimu okna) |
| `fps` | 0 | Limit snímků za sekundu, 0 = bez limitu (rozhoduje vertikální synchronizace) |
| `vsync`, `fullscreen` | true, false | Vertikální synchronizace, celá obrazovka bez rámečku (nativní rozlišení monitoru) |
| `music`, `playIntro` | true, true | Hudba na pozadí, intro raylib |
| `gridSize` | 128 | Počet buněk na hraně krychle (16 - 256) |
| `rule` | `4/4/5/M` | Pravidlo při startu |
| `wrapEdges` | false | Buňky na protilehlých stěnách krychle jsou sousedé |
| `simSpeed` | 10 | Generací za sekundu (až 60, zaokrouhleno na nejbližší krok panelu), 0 = co nejrychleji |
| `rule2D`, `mode2D` | `2-3/3/2/M`, false | Pravidlo 2D hry, start ve 2D hře |
| `randomCore`, `randomDensity` | 0.3, 0.3 | Náhodné vyplnění krychle: velikost jádra a hustota (výběr presetu nastaví jeho doporučené vyplnění) |
| `randomCore2D`, `randomDensity2D` | 0.8, 0.3 | Náhodné vyplnění 2D hry |
| `renderScale` | 1 | Vnitřní rozlišení (0.25 - 1), sniž ho pro vyšší rychlost |
| `bloomStrength`, `exposure` | 0.12, 1 | Záře (0 - 0.5) a jas (0.2 - 4) |
| `fxaa`, `transitions`, `reflections` | true | Vyhlazování, plynulé přechody, odrazy v podlaze |
| `fogDensity` | 0.0005 | Objemová mlha (0 - 0.004), 0 = vypnuto |
| `cellLightStrength`, `labLightStrength` | 1, 1 | Světlo buněk (0 - 5) a stropních světel laboratoře (0 - 4) |
| `xrayStrength` | 0.35 | Jas rentgenu (0.05 - 1.5) |
| `cellGap` | 0 | Mezera mezi buňkami (0 - 0.45) |
| `mouseSensitivity`, `invertMouseY` | 1, false | Rozhlížení myší (citlivost 0.1 - 5) |
| `fov` | 60 | Svislé zorné pole ve stupních (30 - 110) |
| `cameraMode`, `autoRotate` | orbit, false | Kamera krychle: `orbit`, `flight` nebo `cinematic`, automatické otáčení |
| `orthographic` | false | Ortografická orbitální kamera |
| `cellFilter`, `xray` | all, false | Zobrazené buňky (`all`, `alive`, `dying`), rentgen |
| `sectionMode`, `sectionAxis` | off, x | Řez `off`, `cut` nebo `slice` v ose `x`, `y` nebo `z` |
| `sectionPosition`, `sectionThickness` | -1, 1 | Poloha řezu v buňkách (-1 = střed mřížky), počet vrstev (1 - 16) |
| `gridOpacity`, `gridWidth` | 0.3, 1 | Čáry po hranicích buněk na zadních stěnách krychle, pod 2D hrou a v rovině řezu: průhlednost (0 - 1, 0 = vypnuto), tloušťka v pixelech (0.5 - 4) |

## Výkon

Když hra s velkou mřížkou běží pomalu, sniž `renderScale` (*RESOLUTION* na záložce GFX) nebo vypni `reflections`.

**Notebooky se dvěma grafickými kartami.** Windows často spouští programy s OpenGL na pomalé integrované grafice. Hra si u ovladačů NVIDIA a AMD řekne o výkonnou kartu a záložka GFX ukazuje, na které kartě hra běží (*GPU*). Pokud tam pořád vidíš integrovanou (Intel nebo AMD Radeon Graphics), vyber hru v Nastavení Windows → Systém → Obrazovka → Grafika a nastav jí *Vysoký výkon*, nebo jí v Ovládacích panelech NVIDIA přiřaď vysoce výkonný procesor NVIDIA. Na baterii nebo v tichém režimu napájení běží grafická karta také mnohem pomaleji.

## Parametry příkazové řádky

Hlavně pro testování a pořizování snímků. Samy se do `config.ini` neukládají, ale hodnotu, kterou změní v ovládacím panelu, uloží *SAVE TO CONFIG.INI*.

| Parametr | Účinek |
| --- | --- |
| `--no-intro`, `--mute` | Bez intra, bez hudby |
| `--preset N`, `--size N` | Start s presetem číslo N (od 0) / s velikostí mřížky N |
| `--resize N` | Po jedné sekundě změní velikost mřížky na N |
| `--cinematic`, `--fly`, `--no-hud` | Start filmového průletu / volného letu, skryté rozhraní |
| `--menu N`, `--show-help` | Otevře ovládací panel na záložce N (0 = SIM ... 3 = GFX) / otevře nápovědu |
| `--screenshot soubor.png --delay S` | Po S sekundách uloží snímek obrazovky a skončí (ovládací panel zůstane zavřený, pokud není zadané `--menu`) |
| `--ortho`, `--view NÁZEV` | Ortografický pohled / pohled zepředu, zezadu, zleva, zprava, shora, zdola nebo izometricky (`front`, `back`, `left`, `right`, `top`, `bottom`, `iso`) |
| `--yaw A`, `--pitch A`, `--zoom F` | Směr kamery v radiánech / násobek vzdálenosti orbitu (< 1 = blíž) |
| `--xray`, `--gap G` | Rentgen / mezera mezi buňkami (0 - 0.45) |
| `--section cut\|slice`, `--section-axis N`, `--section-pos P` | Režim řezu, osa (0 = X, 1 = Y, 2 = Z) a poloha v buňkách |
| `--bloom B`, `--fog D`, `--lablight L`, `--celllight C`, `--reflections 0\|1` | Přepíše tato grafická nastavení |
| `--pivot-click X Y`, `--cube-mouse U V` | Po jedné sekundě klikne prostředním tlačítkem do bodu obrazovky X, Y / předstírá myš nad navigační krychlí (U, V od 0 do 1) |
| `--double-click` | Po dvou sekundách dvojklik prostředním tlačítkem (návrat doprostřed krychle) |
| `--2d`, `--toggle-2d S` | Start ve 2D hře / po S sekundách přepne mezi 3D a 2D |
| `--zoom-at X Y F` | 2D hra: po jedné sekundě přiblíží F-krát k bodu obrazovky X, Y (jako kolečko myši) |
| `--seed N`, `--stop-at G` | Pokaždé stejné náhodné vyplnění / pauza v generaci G (opakovatelné snímky) |
| `--paint-demo` | Prázdná mřížka, vrstva na kreslení a myš nakreslí kruh |

## Poděkování

- Původní 2D verzi inspiroval Programming With Nick a jeho [Conway's Game of Life tutorial in C++ & raylib - OOP](https://youtu.be/daFYGrXq0aw?si=TnnAfXES8tl2I8s9) ([repozitář](https://github.com/educ8s/CPP-Game-Of-Life-with-raylib)).
- [raylib](https://www.raylib.com/) a [raygui](https://github.com/raysan5/raygui) od Ramona Santamarii, včetně stylu raygui „cyber“ (licence zlib).
- Tone mapping AgX: polynomiální aproximace od Benjamina Wrensche (licence MIT), podle AgX od Troye Sobotky.
- Bloom podle Jorge Jimeneze, „Next Generation Post Processing in Call of Duty: Advanced Warfare“ (SIGGRAPH 2014).
- FXAA podle Timothyho Lottese.
- 3D presety pravidel sesbíral [Softology](https://softologyblog.wordpress.com/).

Děkuji.

## Licence

GPL-3.0, viz [LICENSE](LICENSE).

# Užijte si Hru života!

## Pokud se vám tenhle repozitář líbí, můžete mi **[koupit kávu](https://www.buymeacoffee.com/michalsara)**. Děkuji!
