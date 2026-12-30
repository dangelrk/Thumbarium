# Prüfung auf dem Mac: Kataloge zwischen den Systemen

Auftrag für Claude auf dem Mac. Bitte alles selbst ausführen, der Nutzer gibt nichts von
Hand ein. Nur nachfragen, wo es hier steht.

**Worum es geht:** SQLite ist jetzt Teil des Quelltexts und kann ganze Kataloge
verschlüsseln. Im selben Release muss jedes System die Kataloge der anderen lesen und
beschreiben können. Unter Windows ist das gebaut und getestet, auf dem Mac noch nie. Von
dieser Prüfung hängt ab, ob der Zweig auf `main` kommt.

## Regeln

- Auf dem Zweig `verschluesselung` bleiben. Nicht nach `main` übernehmen, kein Release, kein Tag.
- Committen und pushen auf diesem Zweig ist ausdrücklich erlaubt.
- Vorhandene Dateien in `tests/data/exchange` nie ändern, ersetzen oder löschen, auch nicht,
  wenn ein Test an ihnen scheitert. Tests nicht abschwächen, damit sie grün werden.
- Keine echten Kataloge und Medien des Nutzers anfassen. Ein laufendes Thumbarium nicht beenden.
- Dateien in `thirdparty/` nicht ändern.
- Commits auf Deutsch.

## 1. Stand holen

Vorher `git status`: Liegen dort Änderungen, nichts verwerfen, sondern den Nutzer fragen.

```sh
git fetch origin
git switch verschluesselung
git pull --ff-only
```

## 2. Bauen

Es muss genau Qt 6.12.1 sein, mit dem Zusatzmodul „Qt Image Formats“:
`ls ~/Qt/6.12.1/macos`. Liegt Qt woanders, die Pfade anpassen. Fehlt diese Version, den Nutzer
bitten, sie im Qt-Installer zu ergänzen, und hier anhalten. Die Versionsprüfung in
`CMakeLists.txt` nicht umgehen.

```sh
export PATH=~/Qt/6.12.1/macos/bin:~/Qt/Tools/CMake/CMake.app/Contents/bin:~/Qt/Tools/Ninja:$PATH
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=$HOME/Qt/6.12.1/macos
cmake --build build
```

Fehlt etwas in `deps/`, nennt CMake das passende Skript aus `scripts/`, siehe
[BUILD.md](BUILD.md). Kennt der Bauordner noch ein älteres Qt, `cmake --fresh` mit denselben
Angaben benutzen.

## 3. Kataloge austauschen

```sh
THUMBARIUM_SAMPLES=make build/tests/tst_exchange
git status --short tests/data/exchange
```

Der Test liest und beschreibt Kopien der Kataloge von Windows. Außerdem müssen genau diese
sechs Dateien neu sein, und keine vorhandene darf geändert sein:

```
macos-content.thumbarium          windows-macos-content.thumbarium
macos-open.thumbarium             windows-macos-open.thumbarium
macos-whole.thumbarium            windows-macos-whole.thumbarium
```

Danach ohne die Variable, zusammen mit allen anderen Tests:

```sh
ctest --test-dir build --output-on-failure
```

Es sind fünf Testprogramme. Übersprungene Tests ansehen und im Ergebnis nennen.

## 4. Paket

Das Skript wurde geändert, weil das Datenbank-Plugin von Qt entfällt. Es würde ein
vorhandenes Paket gleicher Version überschreiben, deshalb ein solches in `build/release/`
vorher umbenennen und danach zurückbenennen.

```sh
sh install/macos/make_dmg.sh
find build/dmg/image/Thumbarium.app -name '*sqlite*'
```

Zu finden sein darf nur der Lizenztext `SQLite3MultipleCiphers-LICENSE.txt`, kein
`libqsqlite.dylib`. Das neue Paket nicht veröffentlichen.

## 5. Ergebnis zurückgeben

Unten den Abschnitt „Ergebnis“ ausfüllen, dann:

```sh
git add tests/data/exchange docs/MAC-PRUEFUNG.md
git commit -m "Musterkataloge und Ergebnis der Prüfung vom Mac"
git push
```

**Wenn etwas scheitert:** Die sechs Kataloge nur mitgeben, wenn `tst_exchange` ganz grün ist.
Sonst neu entstandene löschen (nur die eigenen, noch nicht committeten) und das Ergebnis mit
der genauen Fehlermeldung trotzdem committen und pushen. Reine Baufehler auf dem Mac dürfen
in `CMakeLists.txt`, `src/`, `tests/` und `install/macos/` behoben werden, wenn Windows davon
nicht betroffen ist: als eigener Commit mit Begründung. Am Dateiformat, an der
Verschlüsselung und an der Berechnung des Schlüssels nichts ändern.

Zum Schluss dem Nutzer in zwei, drei Sätzen sagen, ob es geklappt hat, und dass es unter
Windows weitergeht. Dort liest `tst_exchange` die Kataloge vom Mac; erst danach geht der
Zweig auf `main`.

## Ergebnis

- Datum, macOS, Compiler, Qt: 30.12.2026, macOS 26.7.5 (Apple Silicon), Apple clang 21.0.0, Qt 6.12.1
- Gebaut, neue Warnungen: ja, mit `cmake --fresh`, weil der Bauordner noch Qt 6.12.0 kannte. Keine Warnungen.
- `tst_exchange` (bestanden / gescheitert): bestanden, 18 von 18, auch alle Kataloge von Windows
- Alle Tests (bestanden / gescheitert / übersprungen, warum): alle fünf Programme bestanden, nichts gescheitert.
  Übersprungen in `tst_catalog`: `networkDrive` und `otherDiskAtShare` (keine Freigabe angegeben),
  `partlyRead` und `substDrive` (nur unter Windows), `twins` (das Dateisystem lässt nicht beide Namen zu).
  In `tst_media`: `installedFonts` (kein Ordner mit Schriften angegeben).
  In `tst_ui`: `appearance` (braucht echte Fenster).
- Sechs neue Kataloge vorhanden, alte unverändert: ja, die alten per SHA-256 verglichen
- Paket: gebaut, darin nur `SQLite3MultipleCiphers-LICENSE.txt`, kein `libqsqlite.dylib`. Nicht
  veröffentlicht, das vorhandene Paket 0.6 liegt unverändert an seinem Platz.
- Änderungen am Quelltext: keine
