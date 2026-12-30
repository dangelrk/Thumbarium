# Prüfung auf dem Mac

Auftrag für Claude auf dem Mac. Bitte alles selbst ausführen, der Nutzer gibt nichts von
Hand ein. Nur nachfragen, wo es hier steht.

**Worum es geht:** Dass beide Systeme dieselben Kataloge lesen und schreiben, ist geprüft,
siehe unten. Danach kam dazu, auf `main`: Kataloge mit Passwort sind ganz verschlüsselt,
vorhandene lassen sich umwandeln, das Passwort ändern tauscht die Datei aus, Vorschauen
lassen sich nachträglich verkleinern, und auffrischen lässt sich auch nur ein Ordner oder eine
Auswahl. Gebaut und getestet ist das bisher nur unter Windows.

## Regeln

- Auf `main` bleiben. Kein Release, kein Tag, keine neue Versionsnummer.
- Committen und pushen auf `main` ist für diese Prüfung erlaubt.
- Vorhandene Dateien in `tests/data/exchange` nie ändern, ersetzen oder löschen. Tests nicht
  abschwächen, damit sie grün werden.
- Keine echten Kataloge und Medien des Nutzers anfassen. Ein laufendes Thumbarium nicht beenden.
- Dateien in `thirdparty/` nicht ändern. Commits auf Deutsch.

## 1. Stand holen und bauen

Vorher `git status`: Liegen dort Änderungen, nichts verwerfen, sondern den Nutzer fragen.

```sh
git switch main
git pull --ff-only
export PATH=~/Qt/6.12.1/macos/bin:~/Qt/Tools/CMake/CMake.app/Contents/bin:~/Qt/Tools/Ninja:$PATH
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH=$HOME/Qt/6.12.1/macos
cmake --build build
```

## 2. Testen

```sh
ctest --test-dir build --output-on-failure
```

Es sind fünf Testprogramme. Wichtig sind hier `tst_exchange` (darin `converted`,
`passwordInPlace`, `changedMeanwhile`) und in `tst_ui` `encryptCatalog`, `smallerPictures` und
`refreshPart`, in `tst_catalog` alle, die mit `refresh` anfangen,
und in `tst_media` `fits`, `damagedFits`, `fitsBrightSky` und `filmWithPalette`.
Übersprungene Tests im Ergebnis nennen.

## 3. Zwei Programme an einem Katalog

Auf dem Mac verliert ein Programm alle Sperren auf eine Datei, sobald es irgendeinen eigenen
Zugriff auf sie schließt. Thumbarium liest den Anfang der Datei deshalb über SQLite. Bitte im
Quelltext nachsehen, ob ein geöffneter Katalog noch an anderer Stelle mit `QFile` oder `fopen`
geöffnet wird, und das im Ergebnis nennen.

## 4. Ergebnis zurückgeben

Den Abschnitt „Ergebnis“ ausfüllen, committen und pushen, auch wenn etwas scheitert, dann mit
der genauen Fehlermeldung. Reine Baufehler auf dem Mac dürfen behoben werden, wenn Windows
davon nicht betroffen ist: als eigener Commit mit Begründung. Am Dateiformat, an der
Verschlüsselung und an der Berechnung des Schlüssels nichts ändern. Zum Schluss dem Nutzer in
zwei, drei Sätzen sagen, ob es geklappt hat.

## Ergebnis

- Datum, macOS, Compiler, Qt, Commit: 30.12.2026, macOS 26.7.5 (Apple Silicon), Apple clang 21.0.0, Qt 6.12.1, `67d018e`
- Gebaut, neue Warnungen: ja, keine Warnungen
- Alle Tests (bestanden / gescheitert / übersprungen, warum): alle fünf Programme bestanden, nichts gescheitert,
  auch alle oben genannten Tests. `tst_exchange` 24 von 24, die Musterkataloge sind unverändert (SHA-256).
  Übersprungen in `tst_catalog`: `networkDrive` und `otherDiskAtShare` (keine Freigabe angegeben),
  `partlyRead` und `substDrive` (nur unter Windows), `twins` (das Dateisystem lässt nicht beide Namen zu).
  In `tst_media`: `installedFonts` (kein Ordner mit Schriften angegeben). In `tst_ui`: `appearance` (braucht echte Fenster).
- Andere Zugriffe auf den geöffneten Katalog: im Quelltext keine gefunden (gelesen, nicht mit zwei Programmen ausprobiert).
  - `DataBase::open()` liest den Anfang über SQLite (`headOfSqlite`).
  - `saltOf()` und `syncFile()` benutzen `QFile`, aber nur für die neue Datei `*.new`: vor dem Öffnen, nach dem Schließen
    und nach einem gescheiterten Austausch. `isWhollyEncrypted(fileName)` ruft im Programm niemand auf, nur der Test.
  - `create()`, `replaceBy()` und `exchange()` benennen nur um, löschen und fragen Angaben ab, das öffnet nichts.
  - Einlesen, Duplikatprüfung und Bearbeitungsmodus öffnen Dateien der Medien. Liegt der Katalog im Ordner des Mediums,
    lehnt `ScanJob` das ab. Der Vergleich geht nach dem Pfad: Über einen Hardlink oder einen zweiten Einhängepunkt
    könnte der Katalog mit „Alle übrigen Dateien“ trotzdem gelesen werden. Das ist sehr unwahrscheinlich, nicht geändert.
- Änderungen am Quelltext: keine

## Früheres Ergebnis: Austausch der Kataloge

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
