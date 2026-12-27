# Plan: doppelte Filme finden

Stand: Dezember 2026. Alles hier ist umgesetzt, offen ist nur, was unter „Später“ steht.

Eine Ansicht zeigt alle Filme, die es mehrfach gibt, mit Vorschaubildern und über alle Medien
hinweg. Im Bearbeitungsmodus lassen sie sich dort löschen. Wer keinen Partner mehr hat,
verschwindet aus der Ansicht.

Grundlage ist DupeMovies (Python, liest nur Namen aus Textlisten). Übernommen werden die
Erkennung der Titel und die Bewertung, neu geschrieben in C++. Thumbarium weiß mehr als die
Listen: echte Auflösung, Codec, Tonspuren, Länge, Größe und Fingerabdruck.

## 1. Was gilt als doppelt?

Verglichen werden nur Videos (`GT_VIDEO`), über alle Medien des Katalogs hinweg. Welche Ordner
dazugehören, legt der Benutzer fest, siehe Abschnitt 2. Dort gilt jedes Video als Film.

Besteht ein Name nur aus einer Folgennummer (`S01E02.mkv`, `1x02.mkv`), hat er keinen Titel und
wird nur über den Fingerabdruck verglichen. Dasselbe gilt für `101.mkv`, wenn die meisten Dateien
im Ordner so heißen; ein einzelner Film darf `300` heißen. Das betrifft Platten ohne Serienordner,
etwa mit Dokus und Shows.

| Stufe | Bedingung |
|---|---|
| gleiche Datei | Größe und Fingerabdruck gleich, auch bei anderem Namen. Der Fingerabdruck kennt nur den Anfang, deshalb wird vor dem Löschen genauer verglichen |
| sicher | gleicher Titel, Jahr gleich oder überall ohne, Länge passt |
| wahrscheinlich | gleicher Titel, aber Jahr nur bei einem Teil oder Länge unbekannt |
| möglich | ähnlicher Titel (Tippfehler), oder gleicher Titel bei anderer Länge, oder anderes Jahr bei gleicher Länge |

- Titel wie in DupeMovies: ohne Auflösung, Codec, Ton, Fassung und Quelle, Umlaute
  vereinheitlicht, römische Zahlen, Jahr getrennt. `Alien 3` bleibt etwas anderes als `Alien`.
- Länge passt: höchstens 2 % Unterschied, auch nach Umrechnung von 25 auf 24 Bilder je Sekunde
  (PAL).
- Fassungen (Extended, Director's Cut, Open Matte, IMAX ...) sind feste Kennzeichen, egal wie sie
  geschrieben sind. Sie stehen als Tags an den Kacheln, und die Suche nach `open matte` findet auch
  `Open.Matte`. Nennt nur eine Kopie eine andere Fassung, müssen die Längen auf 0,5 % passen.
- Kürzel wie `UC`, `KF`, `OM` und `SE` gelten nur in Großbuchstaben. Was sonst vor
  `CUT`, `FASSUNG`, `EDITION` oder `VERSION` steht (`JAPAN FASSUNG`), ist „Other version“, aber nur bei
  bekannten Wörtern: `Saw III CUT` und `Saw IV CUT` sind zwei Filme. `DOKU`
  gehört zum Titel, denn das ist ein anderer Film.
- Wörter, die auch in Titeln vorkommen (`English`, `German`, `Complete`, `2.0` ...), zählen nur hinter
  einer eindeutigen Angabe oder in Großbuchstaben. Sonst wäre `Johnny English` nur „johnny“. Lieber
  fehlt ein Partner, als dass zwei Filme einer werden.
- Namen von Kameras und Disks (`IMG_0001`, `VTS_01_1`, `00001`) sind kein Titel, dort zählt nur der
  Fingerabdruck.
- Eine längere Fassung (Extended, Director's Cut) ist ein Duplikat, aber nur „möglich“. Meist ist
  sie die, die man behalten will, deshalb steht sie bei der Bewertung vor der Auflösung.
- `CD1` und `CD2` desselben Films sind keine Partner.
- 2D und 3D sind verschiedene Filme, ebenso Neuverfilmungen (anderes Jahr und andere oder unbekannte
  Länge). Eine Kopie ohne Jahr kann zwei davon in eine Gruppe bringen, dann als „möglich“.

### Anders als in DupeMovies

Mit den vorhandenen Listen (9819 Filme) findet DupeMovies 935 Gruppen, davon 789 über mehrere
Platten. Die drei größten sind Fehltreffer: 28 Folgen „Nonstop Nonsens t00, t01 ...“, 19 mal
„Traumschiff d2, d22 ...“ und 11 mal „Looney Tunes ... t02, t03 ...“. Zwei Gründe:

- Nur Zahlen, die allein stehen, unterscheiden Titel. Künftig zählen auch die in `t01` und `d22`.
- Ähnlichkeit wird weitergereicht: A wie B, B wie C, also alle zusammen. Künftig muss ein
  ähnlicher Titel zu jedem in der Gruppe passen.

Ähnliche Titel sind anfangs ausgeschaltet („Auch ähnliche Titel“). Gleiche Titel allein
liefern dort 866 Gruppen.

## 2. Was wird verglichen?

Jeder ordnet seine Platten anders, feste Ordnernamen im Programm passen nur zufällig. Deshalb gibt
es das Fenster „Ordner wählen“, erreichbar im Menü „Ansicht“ und in der Zeile unter der Liste. Von
selbst öffnet es sich nicht, denn die Voreinstellung liefert schon ein Ergebnis:

- Ein Baum aller Medien und Ordner mit Häkchen. Ein Häkchen gilt für alles darunter, einzelne
  Unterordner lassen sich wieder ausnehmen.
- Eine Liste von Ordnernamen, die überall ausgenommen sind, auch auf Medien, die erst später
  dazukommen. Groß- und Kleinschreibung zählt nicht. Vorgeschlagen werden `Series`,
  `Series to check`, `Series to watch` und `Serien`.
- Ohne eigene Auswahl ist alles angekreuzt außer diesen Namen. Wer nichts einstellt, bekommt also
  trotzdem ein brauchbares Ergebnis.
- Darunter steht, wie viele Filme das sind.

Gemerkt wird die Auswahl in den Einstellungen des Programms, je Katalog wie die Aufträge. Medien
werden dort über `Folder.token` und den Pfad darin festgehalten, denn Nummern werden wieder vergeben.

Ein eigenes Namensschema kommt später, siehe unten. Die Ordner lösen den größten Teil des Problems,
und die eingebaute Erkennung ist bei Filmen schon brauchbar.

## 3. Die Ansicht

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

Neuverfilmungen lassen sich an den Bildern unterscheiden. Bekommt eine beim Umbenennen ihr Jahr,
fällt sie aus der Gruppe, wenn die anderen ein anderes Jahr nennen und die Länge nicht passt.

## 4. Sortieren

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

## 5. Löschen

Alles bleibt, wie es ist: Bearbeitungsmodus, Rückfrage, Papierkorb, `OriginalJob` prüft Medium,
Größe und Datum. Dazu kommt:

- Vor der Rückfrage sieht `CopyCheck` nach, ob von jeder ausgewählten Datei wirklich eine andere
  Kopie bleibt: noch im Katalog und auf der Platte, lesbar, mindestens „wahrscheinlich“ derselbe Film
  wie genau diese Datei, und nicht dieselbe Datei über ein zweites Medium. Bei „gleiche Datei“
  werden zwölf Stellen bis zum Ende verglichen, denn eine abgebrochene Kopie ist hinten leer. Bleibt
  keine, sagt die Rückfrage das deutlich und nennt die Dateien. Liegen die anderen Kopien auf Medien,
  die nicht angeschlossen sind, steht auch das da. Das gilt in der Ansicht „Doppelte Filme“,
  anderswo sind die Gruppen nicht bekannt.
- „Alle außer der besten auswählen“ wählt nur aus, für die ausgewählten Gruppen und nie bei
  „möglich“, bei einem besseren Bild als dem der „besten“ Kopie oder bei Dateien, die noch nicht
  eingelesen sind. Gelöscht wird nichts von selbst.
- Dateien auf Medien, die nicht angeschlossen sind, sind blasser. Löschen lassen sie sich erst,
  wenn die Platte da ist.

### Welche ist die beste?

Der Reihe nach: lesbar, vollständig, nicht in einem Ordner `preview`, ein ganzer
Film vor einer CD davon, kein Line Dubbed, nicht aus dem Fernsehen (HDTV, TVRIP), nicht hochgerechnet,
Fassung (Uncut, Extended ... vor ohne Angabe vor Cut), Auflösung, Remastered oder IMAX, H.265 oder AV1 vor H.264 vor älteren, Ton,
mkv vor mp4 vor avi. Sind alle gleich lang, ist es dieselbe Fassung, dann zählt die Auflösung zuerst. Auflösung, Codec und Ton kommen aus der Datei. Nur wo sie noch nicht gelesen
ist, zählt der Name.

### Kein Duplikat

„Kein Duplikat“ trennt die ausgewählten Dateien vom Rest ihrer Gruppe. Ist die ganze Gruppe
ausgewählt, sind alle voneinander verschieden. Das steht im Katalog (Tabelle `FilmApart`, Paare von
Dateien), zieht also mit ihm um. Eine dritte Kopie bringt zwei getrennte nicht wieder zusammen. Mit
„Auch zeigen, was als ‚kein Duplikat‘ markiert ist“ im Fenster „Ordner wählen“ erscheinen sie wieder,
mit dem Zeichen ≠, und „Doch ein Duplikat“ nimmt es zurück.

## 6. Umsetzung

- `src/core/filmtitle`: Name zu Titel, Jahr, Fassung und Zahlen, ohne
  Datenbank und Oberfläche, daher leicht zu testen. Die Beispiele aus den Tests von DupeMovies
  kommen mit.
- `src/core/duplicates`: Gruppen, Stufe und beste Kopie aus einer Liste von Filmen.
- `EntryModel`: Die Suche liest hier erst alle Filme, bildet Gruppen und liefert dann. Das weicht
  von heute ab, wo Treffer einzeln eintreffen. Der Fortschritt läuft weiter, Abbrechen auch.
  Die Grenze von 50000 Dateien schneidet nie eine Gruppe durch. Die Zahlen am Ordnerbaum kommen aus
  demselben Ergebnis.
- Während ein Medium eingelesen wird, kommen neue Dateien nicht einzeln dazu. Neu berechnet wird,
  wenn der Auftrag fertig ist.
- Was der Name eines Films sagt (Titel, Jahr, Teil, Fassungen ...), steht in der Tabelle `Film`.
  Es jedes Mal neu zu ermitteln, dauert bei 64.786 Videos 1,2 Sekunden, auf langsamen Rechnern 7.
  Vorhandene Kataloge bekommen sie beim ersten Öffnen. `user_version` bleibt 5: Ältere Programme
  kennen die Tabelle nicht, und ein Trigger entfernt den Eintrag, wenn sie eine Datei umbenennen.
  Was fehlt, wird beim nächsten Öffnen ergänzt. Erkennt `FilmTitle` künftig etwas anders, muss `Rules`
  in `filmrecord.cpp` erhöht werden, dann wird alles neu eingetragen.
- SQLite sortiert alle Filme aus, deren Titel und Fingerabdruck nur einmal vorkommen. Geladen
  werden nur die übrigen. Gemessen mit 64.786 Videos: 0,13 Sekunden, gedrosselt 0,33, rund 5 MB.
- Verschlüsselte Kataloge gehen ebenso, Dateinamen sind dort lesbar.

## Reihenfolge

1. Sortieren nach Auflösung, Ton und Codec, nützt sofort überall (erledigt)
2. `filmtitle` und `duplicates` mit Tests, Vergleich mit DupeMovies an den echten Listen
   (erledigt)
3. Ansicht mit Gruppen, Marke, Statuszeile und Verschwinden nach dem Löschen, vorerst mit den
   vorgeschlagenen Ordnernamen (erledigt)
4. Fenster „Ordner wählen“ (erledigt)
5. Warnung vor dem Löschen aller Kopien, „Alle außer der besten auswählen“, blasse Kacheln (erledigt)
6. Ähnliche Titel als Schalter im Fenster „Ordner wählen“ (erledigt)

7. Doppelte Serien anzeigen (erledigt)

## Doppelte Serien

Hier sind nicht die Dateien doppelt, sondern Ordner. Dateinamen und Staffelordner (`S1`, `Staffel 2`)
sind überall gleich und sagen nichts.

- Gesucht wird in den Ordnern, die für Filme nie durchsucht werden (`Series`, `Series to check` ...).
  Jeder Ordner direkt darin ist eine Serie. Verglichen wird nur sein Name, bereinigt wie ein
  Filmtitel: `Series/Airwolf` und `Series to check/Airwolf 1080p x265` sind Partner.
- Zwei verschiedene Jahre sind zwei Serien. Hat nur eine ein Jahr (`Duck Tales`, `Duck Tales (2017)`),
  ist es „vielleicht eine andere Serie“.
- Die Ansicht zeigt Ordner mit Zahl der Folgen, Auflösung, Codec und einem Vorschaubild.
- `src/core/series` liest Staffel und Folge aus den Dateinamen (`S01E02`, `1x02`, `102`, `E12` ...)
  und sagt, welche Folgen nur andere Kopien haben. Das geht nur, wenn vier Fünftel der Namen eine
  Nummer haben und alle Kopien gleich zählen, sonst steht dort nichts.
- Der Stern geht zuerst nach Vollständigkeit, dann nach dem Bild.
- Gelöscht wird hier nichts: Eine schlechtere Kopie kann Folgen haben, die der besseren fehlen. Ein
  Doppelklick öffnet den Ordner, dort geht es wie sonst auch.
- Die Namen stehen im Ordnerbaum, gelesen werden nur Serien mit Partner. Gemessen mit 1.354 Serien:
  0,04 Sekunden, gedrosselt 0,16.

## Doppelte Alben

- Ein Album ist ein Ordner mit Musik. Scheiben (`CD1`, `Disc 2`) zählen zum Ordner darüber.
- Album und Interpret kommen aus den Angaben in den Dateien, wenn alle dasselbe sagen, sonst aus
  dem Ordnernamen (`Interpret - Album (1999) [FLAC]`). In verschlüsselten Katalogen zählt nur der
  Ordnername.
- Der Name macht nur Kandidaten, die Stücke müssen es bestätigen. Hat eine Seite keine Titel
  (`Track 01`), zählt die Länge auf eine Sekunde genau, dann aber bei drei Vierteln der Stücke.
  Zwei verschiedene `Greatest Hits` sind also kein Duplikat.
- Beste Kopie: am vollständigsten, dann verlustfrei, Bitrate, Größe. Fehlende Stücke werden genannt.
- Gelöscht wird hier nichts, ein Doppelklick öffnet den Ordner.

## Doppelte Fotos

Es zählt nur der Inhalt (Größe und Fingerabdruck), nie der Name. Löschen, „Kein Duplikat“ und die
Prüfung davor sind dieselben wie bei Filmen. Kleine Dateien werden vor dem Löschen ganz verglichen.

## Eigenes Namensschema

Menü „Ansicht → Namen von Filmen ...“. Es gilt je Katalog und steht auch dort (Tabelle `FilmNaming`).

- Muster mit `{titel}`, `{jahr}` und `{rest}` (auch englisch), eines je Zeile. Das erste, das passt,
  gilt. Was im Titel steht, bleibt im Titel, Fassung und Technik kommen aus dem Rest.
- Was zu keinem Muster passt, erkennt weiter das Programm. Folgennummern (`S01E01`) und
  Kameranamen werden auch mit einem Muster nie zum Titel.
- Eigene Wörter, die nie zum Titel gehören.
- Die Vorschau zeigt bis zu 300 Dateien aus dem Katalog. Nach dem Speichern werden die erkannten
  Titel im Hintergrund neu eingetragen.

## Später

- Ganze Serien und Alben löschen.

## Entschieden

1. Gruppen bleiben beim Sortieren zusammen, abschaltbar.
2. Die längere Fassung ist ein Duplikat, als „möglich“ und nie automatisch ausgewählt.
3. Zuerst nur Filme. Alles in den gewählten Ordnern ist ein Film, Serienordner sind ausgenommen.
4. Der Benutzer wählt die Ordner selbst. Dazu kam das eigene Namensschema.
