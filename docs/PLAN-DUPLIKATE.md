# Plan: doppelte Filme finden

Stand: Dezember 2026. Begonnen mit Schritt 1.

Eine Ansicht zeigt alle Filme, die es mehrfach gibt, mit Vorschaubildern und über alle Medien
hinweg. Im Bearbeitungsmodus lassen sie sich dort löschen. Wer keinen Partner mehr hat,
verschwindet aus der Ansicht.

Grundlage ist DupeMovies (Python, liest nur Namen aus Textlisten). Übernommen werden die
Erkennung der Titel und die Bewertung, neu geschrieben in C++. Thumbarium weiß mehr als die
Listen: echte Auflösung, Codec, Tonspuren, Länge, Größe und Fingerabdruck.

## 1. Was gilt als doppelt?

Verglichen werden nur Filme (`GT_VIDEO`) im ganzen Katalog. Als Film gilt jedes Video, das nicht
unterhalb eines Serienordners liegt: `Series`, `Series to check`, `Series to watch`, `Serien`,
ohne Rücksicht auf Groß- und Kleinschreibung und an jeder Stelle im Pfad. Mehr wird nicht geraten.

Besteht ein Name nur aus einer Folgennummer (`S01E02.mkv`, `1x02.mkv`), hat er keinen Titel und
wird nur über den Fingerabdruck verglichen. Das betrifft Platten ohne Serienordner, etwa mit Dokus
und Shows.

| Stufe | Bedingung |
|---|---|
| gleiche Datei | Größe und Fingerabdruck gleich, auch bei anderem Namen |
| sicher | gleicher Titel, Jahr gleich oder überall ohne, Länge passt |
| wahrscheinlich | gleicher Titel, aber Jahr nur bei einem Teil oder Länge unbekannt |
| möglich | ähnlicher Titel (Tippfehler), oder gleicher Titel bei anderer Länge oder anderem Jahr |

- Titel wie in DupeMovies: ohne Auflösung, Codec, Ton, Fassung und Quelle, Umlaute
  vereinheitlicht, römische Zahlen, Jahr getrennt. `Alien 3` bleibt etwas anderes als `Alien`.
- Länge passt: höchstens 2 % Unterschied, auch nach Umrechnung von 25 auf 24 Bilder je Sekunde
  (PAL).
- Eine längere Fassung (Extended, Director's Cut) ist ein Duplikat, aber nur „möglich“. Meist ist
  sie die, die man behalten will, deshalb steht sie bei der Bewertung vor der Auflösung.
- `CD1` und `CD2` desselben Films sind keine Partner.
- 2D und 3D sind verschiedene Filme.

### Anders als in DupeMovies

Mit den vorhandenen Listen (9819 Filme) findet DupeMovies 935 Gruppen, davon 789 über mehrere
Platten. Die drei größten sind Fehltreffer: 28 Folgen „Nonstop Nonsens t00, t01 ...“, 19 mal
„Traumschiff d2, d22 ...“ und 11 mal „Looney Tunes ... t02, t03 ...“. Zwei Gründe:

- Nur Zahlen, die allein stehen, unterscheiden Titel. Künftig zählen auch die in `t01` und `d22`.
- Ähnlichkeit wird weitergereicht: A wie B, B wie C, also alle zusammen. Künftig muss ein
  ähnlicher Titel zu jedem in der Gruppe passen.

Ähnliche Titel sind anfangs ausgeschaltet („Auch ähnliche Titel“). Gleiche Titel allein
liefern dort 866 Gruppen.

## 2. Die Ansicht

- Neuer Eintrag „Doppelte Filme“ in der Liste der Dateitypen, dazu ein Menüpunkt. Es ist also eine
  Suche wie jede andere, mit denselben Kacheln, Vorschaubildern und Details.
- Gruppen stehen zusammen. Der Hintergrund der Kacheln wechselt von Gruppe zu Gruppe, eine
  Überschrift bräuchte eine andere Liste als `QListView`.
- Unter dem Namen steht das Medium, denn darum geht es hier. Der ganze Pfad wie bei jeder Suche.
- Die beste Kopie jeder Gruppe trägt eine Marke. Es ist nur ein Vorschlag.
- Ist ein Ordner oder Medium gewählt, erscheinen die Gruppen mit mindestens einer Kopie darin,
  aber mit allen Partnern. Dasselbe gilt für den Suchtext.
- Die Statuszeile nennt Gruppen, Dateien und den Platz, der frei würde, wenn je eine Kopie bleibt.

### Nach dem Löschen

Die Gruppen werden nie gespeichert, sondern aus dem Katalog berechnet. Nach jedem Löschen,
Umbenennen oder Auffrischen geschieht das neu. Von vier gleichen Filmen drei gelöscht: Der vierte
hat keinen Partner mehr und fehlt. Was sich nicht löschen ließ (Platte nicht angeschlossen),
bleibt mit seiner Gruppe stehen. Die Stelle in der Liste bleibt erhalten.

## 3. Sortieren

Neu in jeder Ansicht: „Nach Auflösung“, „Nach Ton“ und „Nach Codec“, neben Name, Datum, Größe,
Typ und Länge.

- Auflösung: nach Bildpunkten, nicht nach der Klasse.
- Ton: verlustfrei (TrueHD, FLAC, PCM), DTS, E-AC3 und AC3, AAC und Opus, MP3, andere; bei gleichem
  nach Zahl der Kanäle. Es zählt die Tonspur in der eingestellten Sprache, wie bei den Marken.
  DTS-HD steht im Katalog nur als DTS und lässt sich nicht unterscheiden.
- Codec: nach dem Namen.
- Die neuen Schlüssel kommen ans Ende von `SortKey`, weil die Nummer in den Einstellungen steht.

Bei doppelten Filmen bleiben die Gruppen zusammen: Der Schlüssel ordnet die Kopien in der Gruppe,
und die Gruppen richten sich nach ihrer ersten Kopie. „Gruppen zusammenhalten“ lässt sich
abschalten, dann ist es eine einfache Liste, in der trotzdem nur Duplikate stehen.

## 4. Löschen

Alles bleibt, wie es ist: Bearbeitungsmodus, Rückfrage, Papierkorb, `OriginalJob` prüft Medium,
Größe und Datum. Dazu kommt:

- Sind alle Kopien eines Films ausgewählt, sagt die Rückfrage das deutlich und nennt die Titel.
- „Alle außer der besten auswählen“ wählt nur aus, für die ausgewählten Gruppen und nie bei
  „möglich“. Gelöscht wird nichts von selbst.
- Dateien auf Medien, die nicht angeschlossen sind, sind blasser. Löschen lassen sie sich erst,
  wenn die Platte da ist.

### Welche ist die beste?

Der Reihe nach: lesbar, vollständig, nicht in einem Ordner `preview`, kein Line Dubbed, Fassung
(Uncut, Extended ... vor ohne Angabe vor Cut), Auflösung, H.265 oder AV1 vor H.264 vor älteren, Ton,
mkv vor mp4 vor avi. Auflösung, Codec und Ton kommen aus der Datei. Nur wo sie noch nicht gelesen
ist, zählt der Name.

## 5. Umsetzung

- `src/core/filmtitle`: Name zu Titel, Jahr, Fassung und Zahlen, dazu Serienordner ja oder nein. Ohne
  Datenbank und Oberfläche, daher leicht zu testen. Die Beispiele aus den Tests von DupeMovies
  kommen mit.
- `src/core/duplicates`: Gruppen, Stufe und beste Kopie aus einer Liste von Filmen.
- `EntryModel`: Die Suche liest hier erst alle Filme, bildet Gruppen und liefert dann. Das weicht
  von heute ab, wo Treffer einzeln eintreffen. Der Fortschritt läuft weiter, Abbrechen auch.
  Die Grenze von 50000 Dateien schneidet nie eine Gruppe durch. Die Zahlen am Ordnerbaum kommen aus
  demselben Ergebnis.
- Während ein Medium eingelesen wird, kommen neue Dateien nicht einzeln dazu. Neu berechnet wird,
  wenn der Auftrag fertig ist.
- Das Format der Kataloge bleibt gleich. Verschlüsselte Kataloge gehen ebenso, Dateinamen sind
  dort lesbar.

## Reihenfolge

1. Sortieren nach Auflösung, Ton und Codec, nützt sofort überall
2. `filmtitle` und `duplicates` mit Tests, Vergleich mit DupeMovies an den echten Listen
3. Ansicht mit Gruppen, Marke, Statuszeile und Verschwinden nach dem Löschen
4. Warnung vor dem Löschen aller Kopien, „Alle außer der besten auswählen“, blasse Kacheln
5. Ähnliche Titel als Schalter

## Später

- „Kein Duplikat“ merken, wie die Ignorierliste. In den Einstellungen bliebe das Format gleich,
  aber beim Umzug des Katalogs ginge es verloren. Im Katalog bräuchte es ein neues Format.
- Doppelte Serien, siehe unten.
- Listen „Originale“ und „Schrott“.
- Fotos über den Fingerabdruck.

### Serien und Musik: der Ordner zählt

Hier sind nicht die Dateien doppelt, sondern Ordner. Dateinamen und Staffelordner (`S1`,
`Staffel 2`) sind überall gleich und sagen nichts.

- Serien: Der Ordner direkt unter dem Serienordner ist die Serie. Verglichen wird nur sein Name,
  bereinigt wie ein Filmtitel. `Series/Airwolf 720p` und `Series to check/Airwolf` sind Partner.
- Musik: ebenso der Name des Ordners mit den Stücken, also des Albums. Scheiben (`CD1`, `CD2`)
  zählen zum Ordner darüber. Namen wie `Greatest Hits` brauchen zusätzlich den Interpreten.
- Die Ansicht zeigt dann Ordner statt Dateien, mit Zahl der Dateien, Größe und Länge.
- Schwierig bleibt, was gelöscht werden darf: Eine Kopie kann schlechter sein und trotzdem Folgen
  haben, die der anderen fehlen. Bis das geklärt ist, wird nur angezeigt und nicht gelöscht.

## Entschieden

1. Gruppen bleiben beim Sortieren zusammen, abschaltbar.
2. Die längere Fassung ist ein Duplikat, als „möglich“ und nie automatisch ausgewählt.
3. Zuerst nur Filme. Alles außerhalb der Serienordner ist ein Film.
