# Thumbarium

*Thumbarium is an offline media catalogue for photos, films, music and documents. It reads CDs, DVDs,
hard disks and folders, stores thumbnails in one portable database file and
shows them even when the disk is not connected. Qt 6, for Windows, macOS
(Apple Silicon) and Linux. The documentation is in German.*

> Kataloge der Version 0.1 (Alpha) sind ab Version 0.2 nicht mehr
> verträglich, siehe [Kataloge älterer Versionen](#kataloge-älterer-versionen).
> *Catalogues made by version 0.1 (alpha) cannot be opened any more, please read
> your media again.*
>
> Developed with the help of Claude (an AI
> assistant by Anthropic). Use at your own risk.

Thumbarium ist ein Medienkatalog im Stil von ThumbsPlus:

- Fotos mit Thumbnails, Filme mit Vorschaubildern, PDFs und Comics (CBR, CBZ) mit
  ihrer ersten Seite und der Seitenzahl,
  Musik mit Titel, Interpret, Album und Cover, dazu Office-Dateien, E-Books, Texte,
  Wiedergabelisten und Archive mit einer kurzen Inhaltsangabe
- auch für volle Platten mit Millionen Dateien: Die Namen sind nach kurzer Zeit
  im Katalog und zu finden, der Inhalt wird danach im Hintergrund gelesen, lässt sich
  anhalten und später fortsetzen, und verschwindet das Laufwerk, wartet Thumbarium
- mehrere Medien auf einmal vormerken: Auf verschiedenen Laufwerken werden sie gleichzeitig
  gelesen, auf demselben nacheinander. Das Fenster „Aufträge“ zeigt sie alle mit der
  Datei, die gerade gelesen wird, und die Zahl der Threads lässt sich je Auftrag einstellen
- ob hinter einem Laufwerk eine Festplatte, SSD, ein USB-Stick oder eine CD steckt, lässt sich
  angeben: Danach richtet sich, wie viele Dateien gleichzeitig gelesen werden
- nach dem Einlesen eine Liste der Dateien, die sich nicht lesen ließen, mit dem Grund, auch wenn
  nur ein Teil fehlt. Sie erscheint nach einem Neustart wieder, bis man sie geschlossen hat;
  beim Auffrischen versucht Thumbarium sie erneut
- auffrischen lässt sich das ganze Medium, nur ein Ordner mit allem darunter oder nur eine Auswahl:
  Der Rest des Mediums wird dann nicht angesehen. Ausgewählte Dateien liest Thumbarium neu, auch
  wenn sie sich nicht geändert haben
- Astrofotos (FITS) von Teleskopen wie Seestar und DWARF: Einzelbilder und gestapelte werden für die
  Vorschau aufgehellt und in Farbe gezeigt, dazu Objekt, Belichtung, Gain, Filter, Temperatur des
  Sensors und die Stelle am Himmel. Komprimierte FITS-Dateien zeigt Thumbarium noch nicht
- alles in einer einzigen Katalogdatei (`*.thumbarium`, SQLite), die man
  kopieren und mitnehmen kann
- auf Wunsch mit Passwort: Dann ist die ganze Katalogdatei verschlüsselt, auch alle Namen von
  Medien, Ordnern und Dateien. Zu sehen sind nur Name und Größe der Datei. Ein vorhandener
  Katalog lässt sich in einen verschlüsselten umwandeln, das Passwort lässt sich ändern
- derselbe Katalog lässt sich unter Windows und macOS lesen und schreiben
- Medien lassen sich jederzeit umbenennen, auch während sie gelesen werden. Wurde ein Ordner auf dem
  Medium umbenannt, bekommt er im Katalog denselben Namen und behält Vorschauen und eigene Angaben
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
  und sogar für einzelne Endungen einstellen, auch nachträglich: Kleinere rechnet Thumbarium
  gleich im Katalog um, größere liest es beim Auffrischen vom Medium
- eigene Angaben zu jeder Datei (Darsteller, Produktionsjahr, Ort, was immer gebraucht
  wird), auch für mehrere Dateien auf einmal; sie stehen nur im Katalog
- Fotos mit Kamera, Objektiv, Blende, Belichtungszeit, ISO, Brennweite, Ort, Fotograf,
  Beschreibung und Copyright aus den EXIF-Daten; ein eigener Wert ersetzt den gelesenen
- Suche nach Namen, Titeln, Interpreten, Alben, Objektiven und eigenen Angaben, auch mit regulären Ausdrücken,
  Filter nach Dateityp und Datum; Treffer erscheinen schon während der Suche,
  und im Ordnerbaum steht hinter jedem Ordner, wie viele darin sind
- doppelte Filme über alle Medien hinweg finden (Menü „Ansicht → Doppelte Filme suchen“), auch wenn
  sie verschieden heißen oder verschiedene Fassungen sind; die vermutlich beste Kopie ist markiert;
  welche Ordner verglichen werden, ist wählbar
- doppelte Serien am Namen ihres Ordners erkennen und sehen, welche Folgen einer Kopie fehlen
- doppelte Musikalben finden und sehen, welche Stücke einer Kopie fehlen
- doppelte Fotos am Inhalt finden, egal wie sie heißen
- festlegen, wie Filme benannt sind, falls das Programm einen Titel falsch erkennt
- farbige Tags für Dateityp, Codec, Auflösung, Ton und Fassung eines Films (Extended, DC, Open Matte ...); bei mehreren Tonspuren
  zählt die in der gewählten Sprache, sonst die erste
  (Menü „Ansicht → Ton von Filmen in den Tags“)
- Export als Webseiten: Startseite, Übersichten je Medium, Ordner und Dateiart als
  Kacheln oder Liste, eine Seite je Datei und eine Suche; läuft ohne Server und ohne
  Internet in jedem Browser
- komplett offline, kein Netzwerkzugriff; der Aufnahmeort eines Fotos ist ein Link zu
  Google Maps oder OpenStreetMap (abschaltbar), den erst ein Klick im Browser öffnet
- beim Einlesen werden die Originale nur gelesen; nur wer den „Bearbeitungsmodus“ einschaltet (nach jedem
  Start ist er aus), kann bei angeschlossenem Medium Originale umbenennen, kopieren und
  löschen. Überschrieben wird nie etwas. Gelöscht wird in den Papierkorb; gibt es keinen oder
  reicht sein Platz nicht, fragt Thumbarium, ob es endgültig löschen soll. Eine Datei
  wird nur angefasst, wenn sie sicher die aus dem Katalog ist.
- auch Platten an einem NAS werden wiedererkannt: Beim Einlesen oder Auffrischen legt
  Thumbarium eine kleine versteckte Datei (Vorgabe: `.thumbarium-id`) in den Hauptordner
  des Mediums. An ihr erkennt es eine Platte, die mal am Rechner und mal am NAS hängt.
  In den Einstellungen des Katalogs lassen sich ein anderer Name und die Laufwerke
  wählen (alle beschreibbaren, nur wo nötig, nie). Ohne sie bleibt der Bearbeitungsmodus auf
  Netzlaufwerken gesperrt. Jede Datei enthält eine eigene, weltweit einmalige Nummer.
  Fehlt sie später, fragt Thumbarium beim Auffrischen, ob es noch dieselbe Platte ist
- wer eine Platte samt `.thumbarium-id` kopiert, kopiert auch die Nummer. Am NAS sind
  Original und Kopie dann nicht zu unterscheiden, und der Bearbeitungsmodus könnte die Kopie
  bearbeiten, wenn nur sie verbunden ist. Deshalb die Datei auf der Kopie löschen; wird
  die Kopie eingelesen, bekommt sie eine eigene
- helles oder dunkles Aussehen wie das System oder fest gewählt
  (Menü „Ansicht → Erscheinungsbild“)
- beim Start öffnet Thumbarium den letzten Katalog, immer denselben oder keinen
  (Menü „Katalog → Beim Programmstart“)

## So sieht es aus

Die Bilder zeigen Thumbarium unter macOS mit einem Beispielkatalog.

![Fotos eines Ordners mit Vorschau und Angaben](docs/bilder/fotos-hell.png)
![Filme mit ihren Vorschaubildern, dunkles Erscheinungsbild](docs/bilder/filme-dunkel.png)
![Doppelte Filme aus mehreren Medien, die beste Kopie mit Stern](docs/bilder/duplikate-dunkel.png)

Weitere Bilder liegen in [docs/bilder](docs/bilder).

## Herunterladen

Fertige Pakete stehen unter
[Releases](https://github.com/dangelrk/Thumbarium/releases), eine Vorstellung mit
Bildern auf [planet-rk.de](https://planet-rk.de/thumbarium.html).

## Kataloge älterer Versionen

Das Format der Kataloge hat sich seit der Version 0.1 (Alpha) geändert. Einen
Katalog von damals öffnet Thumbarium nicht mehr, es meldet das und lässt die Datei
unverändert; mit der Version 0.1 bleibt sie lesbar. Umwandeln lässt sie sich nicht:
Bitte einen neuen Katalog anlegen, Dateitypen wählen und die Medien neu einlesen.
Umgekehrt kann die Version 0.1 neue Kataloge nicht öffnen.

Version 0.2 ist das erste richtige Release. Ändert sich das Format in einem späteren,
bringt Thumbarium einen Konverter mit, der Kataloge des vorigen Release übernimmt.
Kataloge der Versionen 0.2 bis 0.6 öffnet die Version 0.7 unverändert.
Ganz verschlüsselte Kataloge gibt es erst seit der Version 0.7, die Version 0.6 und ältere können sie nicht
öffnen. Kataloge, die schon vorher ein Passwort hatten, bleiben nur teilweise verschlüsselt,
bis du sie mit „Katalog verschlüsseln ...“ umwandelst.

Comics (CBR, CBZ) sind seit der Version 0.5 eine eigene Gruppe. CBZ-Dateien, die
schon im Katalog stehen, bekommen ihr Bild beim nächsten Auffrischen des Mediums. CBR muss in
vorhandenen Katalogen einmal bei den Dateitypen angekreuzt werden, bei Medien mit eigener Auswahl auch dort: Waren solche Dateien bisher über
„Alle übrigen Dateien“ nur mit ihrem Namen dabei, gelten sie ohne das Häkchen als nicht mehr gewünscht.

## Bauen

Wer selbst bauen möchte, findet in [docs/BUILD.md](docs/BUILD.md) alle nötigen
Werkzeuge und Bibliotheken mit Versionen und Links.

## Lizenz

GPL-3.0-or-later, siehe [LICENSE](LICENSE). Fremdbestandteile stehen in
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
