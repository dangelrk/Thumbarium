# Thumbarium

*Thumbarium is an offline media catalogue for photos, films, music and documents. It reads CDs, DVDs,
hard disks and folders, stores thumbnails in one portable database file and
shows them even when the disk is not connected. Qt 6, for Windows, macOS
(Apple Silicon) and Linux. The documentation is in German.*

> **Alpha version / Alpha-Version:** zum Ausprobieren, noch nicht für den Alltag.
> Das Format der Kataloge kann sich bis 1.0 ohne Umwandlung ändern, dann müssen
> die Medien neu eingelesen werden. Das gilt auch für diese Version: Kataloge
> älterer Versionen öffnet sie nicht mehr, lässt sie aber unverändert.
> Developed with the help of Claude (an AI
> assistant by Anthropic). Use at your own risk.

Thumbarium ist ein Medienkatalog im Stil von ThumbsPlus:

- Fotos mit Thumbnails, Filme mit Vorschaubildern, PDFs mit ihrer ersten Seite,
  Musik mit Titel, Interpret, Album und Cover, dazu Office-Dateien, E-Books, Texte,
  Wiedergabelisten und Archive mit einer kurzen Inhaltsangabe
- auch für volle Platten mit Millionen Dateien: Die Namen sind nach kurzer Zeit
  im Katalog und zu finden, der Inhalt wird danach im Hintergrund gelesen, lässt sich
  anhalten und später fortsetzen, und verschwindet das Laufwerk, wartet Thumbarium
- alles in einer einzigen Katalogdatei (`*.thumbarium`, SQLite), die man
  kopieren und mitnehmen kann
- auf Wunsch mit Passwort: Bilder und persönliche Angaben (Kamera, Ort, Titel,
  Autor, Album, Inhaltsangabe und alle eigenen Angaben) werden dann verschlüsselt, Datei- und Ordnernamen bleiben lesbar
- ein neuer Katalog nimmt nichts auf, bevor Dateitypen gewählt sind: ganze Gruppen
  oder einzelne Endungen, für den Katalog und auf Wunsch anders für ein Medium.
  So entstehen aus einem Ordner ein Katalog für Bilder und einer für Filme
- Schriften (TTF, OTF, TTC, WOFF) mit Schriftmuster, Familie, Schnitt und Gestalter,
  ohne sie zu installieren
- Dateien vom Amiga: Bilder (ILBM, HAM, EHB, ACBM), Animationen (ANIM), Töne (8SVX,
  16SV, MAUD) und Module (MOD) mit den Namen der Samples; was in einer Datei steckt,
  entscheidet ihr Inhalt, auf Wunsch auch ganz ohne Endung
- Vorschaubilder eines Films lassen sich einzeln entfernen; ist das Medium
  angeschlossen, holt Thumbarium neue, aus denen man sich die besten aussucht
- Größe, Qualität und Zahl der Vorschaubilder lassen sich für jede Art von Datei
  und sogar für einzelne Endungen einstellen
- eigene Angaben zu jeder Datei (Darsteller, Produktionsjahr, Ort, was immer gebraucht
  wird), auch für mehrere Dateien auf einmal; sie stehen nur im Katalog
- Fotos mit Kamera, Objektiv, Blende, Belichtungszeit, ISO, Brennweite, Ort, Fotograf,
  Beschreibung und Copyright aus den EXIF-Daten; ein eigener Wert ersetzt den gelesenen
- Suche nach Namen, Titeln, Interpreten, Alben, Objektiven und eigenen Angaben, auch mit regulären Ausdrücken,
  Filter nach Dateityp und Datum; Treffer erscheinen schon während der Suche
- Export als Webseiten: Startseite, Übersichten je Medium, Ordner und Dateiart als
  Kacheln oder Liste, eine Seite je Datei und eine Suche; läuft ohne Server und ohne
  Internet in jedem Browser
- komplett offline, kein Netzwerkzugriff; der Aufnahmeort eines Fotos ist ein Link zu
  Google Maps oder OpenStreetMap (abschaltbar), den erst ein Klick im Browser öffnet
- die Originale werden nur gelesen; nur wer den „Gott-Modus“ einschaltet (nach jedem
  Start ist er aus), kann bei angeschlossenem Medium Originale umbenennen, kopieren und
  löschen. Überschrieben wird nie etwas, gelöscht wird in den Papierkorb, und eine Datei
  wird nur angefasst, wenn sie sicher die aus dem Katalog ist. Laufwerke ohne
  Seriennummer (Netzlaufwerke unter Linux und meist auch macOS) sind deshalb ausgenommen

## Herunterladen

Fertige Pakete stehen unter
[Releases](https://github.com/dangelrk/Thumbarium/releases), eine Vorstellung mit
Bildern auf [planet-rk.de](https://planet-rk.de/thumbarium.html).

## Bauen

Wer selbst bauen möchte, findet in [docs/BUILD.md](docs/BUILD.md) alle nötigen
Werkzeuge und Bibliotheken mit Versionen und Links.

## Lizenz

GPL-3.0-or-later, siehe [LICENSE](LICENSE). Fremdbestandteile stehen in
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
