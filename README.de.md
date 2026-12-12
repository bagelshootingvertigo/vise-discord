# vise-discord

**Deutsch** · [English](README.md)

Discord Rich Presence für den Titel als **VISE-Plugin**. Läuft mit dem Spiel, ohne extra Launcher.

So sieht es auf Discord aus:

```
Spielt <Name deiner Anwendung>
Mission: <Name>            (oder: Freies Spiel)
Jason · Vice City · fährt Pegassi Tempesta · Fahndung ★★
⏱ 01:23:45
```

- **Charakter:** Jason oder Lucia, auf Wunsch mit eigenem kleinen Bild
- **Region:** grob, zum Beispiel Vice City, Vice Beach / Keys, Port Gellhorn, Leonida Highlands, South Coast
- **Fahrzeug:** Name aus VISEs Fahrzeugkatalog mit 329 Modellen; zu Fuß wird „zu Fuß“ angezeigt
- **Fahndungslevel:** als Sterne
- **Mission:** automatisch erkannt, Namen trägst du selbst ein (siehe unten)
- **Orte:** zum Beispiel „Im Strip-Club“, dazu eigene Orte
- **Sprachen:** Deutsch, Englisch, Spanisch, Französisch, Italienisch, Russisch
- **Timer:** seit Spielstart oder seit Missionsbeginn

Alles geht nur an die Discord-App auf deinem PC, über deren lokale Pipe. Es wird nichts ins Internet gesendet.

---

## 1. Discord-Application anlegen (einmalig, kostenlos)

1. <https://discord.com/developers/applications> öffnen, **New Application** klicken und ihr den Namen des Titels geben.
   Dieser Name erscheint auf Discord hinter „Spielt“.
2. Die **Application ID** kopieren (General Information).
3. Optional: Unter **Rich Presence → Art Assets** Bilder hochladen, mindestens 512×512. Die Schlüssel müssen so heißen:
   - `title`: großes Bild
   - `jason` und `lucia`: kleines Bild unten rechts

   Ohne hochgeladene Bilder zeigt Discord das App-Icon. Es kann ein paar Minuten dauern, bis neue Bilder sichtbar sind.

## 2. Installieren

Voraussetzung: [VISE](https://github.com/letilav0/VISE) ist installiert. Neben deiner Runner-`.exe` liegt also ein Ordner `plugins\`.

Lege diese fünf Dateien nach **`plugins\`**:

```
vise-discord.asi
vise-discord.ini
vise-discord-missions.ini
vise-discord-story.txt
vise-discord-places.ini
```

In `vise-discord.ini` trägst du deine ID ein:

```ini
app_id = 123456789012345678
```

Dann startest du das Spiel, mit laufendem Discord. In der `vise.log` sollte stehen:

```
vise-discord: loaded 0.5.0, ...
vise-discord: connected to Discord
```

Die Anzeige erscheint, sobald du im Spiel bist. Wenn Discord erst nach dem Spiel gestartet wird, versucht es das Plugin alle 15 Sekunden erneut.

In den Discord-Einstellungen muss unter **Aktivitätsprivatsphäre** die Option „Aktuelle Aktivität teilen“ an sein.

## 3. Sprache

```ini
language = auto
```

`auto` nimmt die Anzeigesprache von Windows. Fest einstellen geht mit `de`, `en`, `es`, `fr`, `it` oder `ru`. Eine Sprache, die es nicht gibt, wird Englisch.

Jeden Text kannst du einzeln überschreiben, zum Beispiel `text_driving = cruist`. Leer gelassene `text_*`-Einträge nehmen den Text der gewählten Sprache.

## 4. Missionen: automatisch erkennen, später benennen

Das Spiel verrät keinen lesbaren Missionsnamen. Weder die Skripte noch die Archive enthalten Text, nur Hashes; das ist durch openrage bestätigt. Missionen laufen aber als eigene Skripte, und welche Skripte zur Story gehören, steht in den Spieldateien.

**`vise-discord-story.txt`** listet 720 Story-Skripte. Sie wurden mit [OpenRAGE](https://github.com/Two-Play/openrage) v0.8.0 aus `pack\story000\story000_script.rpf` gelesen; die 16 Bibliotheken, die andere Skripte nutzen, sind herausgenommen. Damit arbeitet das Plugin so:

1. Story-Skripte, die in den ersten 60 Sekunden nach dem Laden laufen (`story_settle_seconds`), sind Steuerskripte und zählen nicht. Wurde so ein Skript früher als `?` gelernt, setzt das Plugin es selbst auf `-`.
2. Startet danach ein Story-Skript und läuft mindestens 20 Sekunden (`story_min_seconds`), zeigt Discord **„Story-Mission“**.
3. Mit `auto_learn = 1` trägt das Plugin das Skript selbst in `vise-discord-missions.ini` ein, mit Zeit und Ort:
   ```ini
   ; gelernt 2026-12-10 20:14  @ Vice City (-1102, 789, 5)
   0x8A1F03C2 = ?
   ```
4. Wann du willst, ersetzt du das `?` durch den Namen. Dann zeigt Discord „Mission: Name“. Ein `-` statt `?` heißt „keine Mission“, zum Beispiel für eine Nebenaufgabe, die fälschlich erkannt wurde.

Ein Restrisiko bleibt: Kleinere Story-Inhalte wie Telefonate oder Nebenaufgaben können auch als „Story-Mission“ erscheinen. Die markierst du mit `-`.

Die Datei ist für Spielversion `1.0.2.1` erzeugt. Bei einem anderen Build können sich die Skripte ändern.

Missionsnamen sind einfach Text in der `.ini`. Eine fertige Liste lässt sich also mit anderen teilen, auch in einer anderen Sprache.

### Von Hand suchen (optional)

Wenn ein Skript nicht in der Story-Liste steht, findest du es so:

1. In `vise-discord.ini` den Wert `log_scripts = 1` setzen.
2. Spielen. Direkt **nachdem eine Mission startet, Pause drücken**. Das schreibt eine Markierung ins Log.
3. In `plugins\vise-discord-scripts.log` nachsehen. Die Zeilen `+ start 0x...` kurz vor oder nach `######## MARK` sind die Kandidaten:
   ```
   [2026-12-10 20:14:03] + start 0x8A1F03C2  @ Vice City (-1102, 789, 5)
   [2026-12-10 20:14:05] ######## MARK  @ Vice City (-1101, 790, 5)
   ```
   Wenn die Mission endet, kommt die passende Zeile `- stop 0x8A1F03C2`. Daran erkennst du das richtige Skript.
4. In `vise-discord-missions.ini` eintragen:
   ```ini
   [missions]
   0x8A1F03C2 = Name der Mission
   ```
5. Spiel neu starten oder VISE neu laden. Wenn die Liste fertig ist, `log_scripts = 0` setzen.

Wenn mehrere eingetragene Skripte gleichzeitig laufen, gewinnt die Zeile weiter oben. Schreib also Hauptmissionen nach oben.

## 5. Orte (`vise-discord-places.ini`)

Bestimmte Orte erkennt das Plugin über die Position. Ab Werk kennt es die drei Strip-Clubs (**NINE1NINE**, **Jack of Hearts**, **Delights Cabaret**), die vier Wohnungen und die 15 Garagen aus dem Spiel. Ohne laufende Mission sieht es auf Discord zum Beispiel so aus:

```
Im Strip-Club
Jason · Delights Cabaret, Port Gellhorn · zu Fuß
```

Während einer Mission bleibt die erste Zeile bei der Mission; der Ort steht dann in der zweiten Zeile.

Einen eigenen Ort trägst du als Zeile in `vise-discord-places.ini` ein:

```ini
Mein Ort = -1102, 789, 30, @home
```

- Das Format ist `Name = x, y, Radius, Text [, interior]`.
- `interior` heißt: Der Ort zählt nur, wenn das Spiel meldet, dass du drinnen bist, also nicht auf der Straße davor.
- Als Text gehen eigene Worte oder `@strip_club`, `@home`, `@garage`, `@bar` und `@club`. Die folgen der eingestellten Sprache.
- Positionen vieler Läden, Bars und Gebäude stehen in VISEs Ortskatalog (`plugins/vise-menu/src/world_poi_catalog.hpp` im VISE-Repository).

Danach VISE neu laden oder das Spiel neu starten.

Für die mitgelieferten Orte stammt die Position aus VISEs Ortskatalog, und der Radius ist geschätzt. Falls einer nicht anschlägt, passe Position oder Radius an.

## 6. Einstellungen (`vise-discord.ini`)

| Schlüssel | Standard | Bedeutung |
|---|---|---|
| `enabled` | `1` | `0` schaltet das Plugin ab |
| `app_id` | leer | deine Discord Application ID (Pflicht) |
| `update_seconds` | `15` | Mindestabstand zwischen Updates (min. 5, Discord-Limit) |
| `show_character` / `show_region` / `show_vehicle` / `show_wanted` | `1` | Teile der zweiten Zeile |
| `timer_per_mission` | `0` | `1` = Timer startet mit jeder Mission neu |
| `language` | `auto` | `auto`, `de`, `en`, `es`, `fr`, `it`, `ru` |
| `text_*` | leer | eigene Texte; leer = Text der Sprache |
| `story_detection` | `1` | Story-Skripte aus `vise-discord-story.txt` als Mission erkennen |
| `auto_learn` | `1` | erkannte Missionsskripte in `vise-discord-missions.ini` eintragen |
| `story_min_seconds` | `20` | so lange muss ein Story-Skript laufen, bevor es zählt |
| `story_settle_seconds` | `60` | Story-Skripte, die so lange nach dem Laden laufen, sind Steuerskripte |
| `large_image`, `small_image_jason`, `small_image_lucia` | `title`, `jason`, `lucia` | Art-Asset-Schlüssel, leer = kein Bild |
| `show_places` | `1` | Orte aus `vise-discord-places.ini` anzeigen |
| `log_scripts` | `0` | Skript-Log für die Missionsliste |
| `mark_key` | `0x13` (Pause) | Taste für die Log-Markierung ([Virtual-Key-Codes](https://learn.microsoft.com/windows/win32/inputdev/virtual-key-codes)) |

## 7. Selbst bauen

Voraussetzung ist Visual Studio 2022 mit „Desktopentwicklung mit C++“.

```
build.cmd              -> build\vise-discord.asi (+ die vise-discord-*-Dateien)
tests\run-tests.cmd    -> Offline-Tests (Discord-Pipe gegen einen Fake-Server, INI, Sprachen, UTF-8)
```

Oder mit CMake: `cmake -B out -A x64 && cmake --build out --config Release`.

Die `.asi` linkt die C-Runtime statisch und braucht nur `KERNEL32` und `USER32`.

Eine neue Sprache kommt in `src/lang.hpp` dazu: einen `Texts`-Block anlegen und in `kLanguages` eintragen.

## Hinweise

- **Im Spiel noch nicht getestet.** Getestet sind Build und Discord-Protokoll (gegen einen nachgebauten Discord-Server), das Einlesen der Konfiguration und die Sprachtabellen. Die Spieldaten kommen über VISE-Natives, die VISE als verifiziert führt, für Build `1.0.2.1`.
- **Die Regionen sind grob.** Die Einteilung stammt aus VISEs Trainer-Menü und richtet sich nur nach den Koordinaten.
- **Tasten:** keine. Pause schreibt nur eine Markierung ins Skript-Log, und nur mit `log_scripts = 1`.
- **Fehlersuche:** Alle Meldungen landen mit dem Präfix `vise-discord:` in der `vise.log`.

## Lizenz und Quellen

`vise-discord` ist freie Software unter der **GNU General Public License v3.0 oder später** ([LICENSE](LICENSE)), mit einer **Namensnennungs-Bedingung** (GPLv3 Abschnitt 7(b)) in [NOTICE](NOTICE): Jeder Fork, jede geänderte Fassung und jedes darauf aufbauende Werk muss die NOTICE-Datei behalten und dieses Projekt in seiner README und in den Notes jedes Releases als Basis nennen:

> Based on vise-discord by bagelshootingvertigo (https://github.com/bagelshootingvertigo/vise-discord)

Versionen bis 0.5.0 (Commit ac33927) wurden unter der MIT-Lizenz veröffentlicht. Fremde Teile behalten ihre eigenen Lizenzen:

- `third_party/vise-sdk/`: VISE SDK-Header, MIT, © letilav0 (<https://github.com/letilav0/VISE>, Commit in `COMMIT`)
- Fahrzeugnamen und Regionsgrenzen stammen aus VISEs `vise-menu` (MIT)
- Das Discord-IPC-Protokoll ist so umgesetzt wie in Ignitions `DiscordPresence.cs` (MIT, <https://github.com/zro-zro-zro-zro/Ignition>)
- `vise-discord-story.txt`: Hashes aus den Spieldateien, gelesen mit OpenRAGE v0.8.0 (GPL-3.0, <https://github.com/Two-Play/openrage>; das Header-Format stammt aus dessen `script6.rs`). Es enthält keine Spieldaten außer diesen Zahlen.
