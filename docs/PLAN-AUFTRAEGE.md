# Plan: mehrere Medien einlesen

Stand: Dezember 2026. Umgesetzt für 0.4, auch das parallele Einlesen. Offen sind Tests mit
echten Laufwerken unter Windows und Linux, siehe Schritt 5.

Verschiedene Laufwerke laufen parallel, dasselbe Laufwerk kommt in die Warteschlange.

Schon heute vertragen sich zwei Aufträge auf verschiedenen Medien eines Katalogs:
Der Stand der Dateien und die Albumbilder sind je Medium getrennt, und jede Änderung
prüft, ob das Medium noch dasselbe ist.

## 0. Vorher beheben (erledigt)

- `ScanJob::work()` liest Medium, Seriennummern und eigene Dateitypen ohne
  `attempt()`. Ist der Katalog gerade belegt, gilt das als „nicht vorhanden“: Die Prüfung
  auf das falsche Medium entfällt, oder eigene Dateitypen werden übergangen.
- Nach „Pause“ und „Fortsetzen“ geht verloren, wie Fotos gelesen werden sollen
  (`setPhotos`, etwa „nur kleine Bilder“).

## 1. Auftragsverwaltung

- Eine Warteschlange ersetzt den einen Auftrag. Hinzufügen, Auffrischen und
  Fortsetzen stellen sich dort an. Jeder Auftrag behält alle seine Optionen und die
  Antworten auf seine Rückfragen.
- Beim Einreihen wird festgehalten, welches Medium gemeint ist (`MediumRecord`, bei
  bekannten auch `Folder.token`, denn Nummern werden wieder vergeben). Beim Start wird
  verglichen: Eine inzwischen gewechselte CD darf nicht unter dem falschen Namen in den
  Katalog. Fehlt das Medium, wartet der Auftrag, statt zu scheitern.
- Dasselbe Medium oder derselbe neue Name lässt sich nicht zweimal einreihen.
  „Fortsetzen“ bietet nichts an, was schon läuft oder wartet.
- Höchstens 3 Medien laufen gleichzeitig, einstellbar von 1 bis 4.
- Nur allein laufen: Komprimieren, Passwort ändern, Medium entfernen oder bearbeiten,
  Import, Export, Einstellungen, Originale bearbeiten, Katalog wechseln oder schließen.
  Solange einer dieser Dialoge offen ist, startet nichts aus der Warteschlange. Warten
  nur Aufträge, ohne dass einer läuft, sind sie erlaubt.
- Nach jedem fertigen Auftrag lädt die Liste einmal still neu, auch wenn andere weiterlaufen.

## 2. Damit sie sich nicht stören

- Threads, umgesetzt: Lesen und Bearbeiten sind getrennt. Eine CD hat immer einen Thread. Auf
  einer Festplatte liest einer (höchstens zwei wären sinnvoll, gemessen ist das nicht), bis zu 6
  bearbeiten. Auf einer sicher erkannten SSD gilt die Zahl der Kerne bis 16, sonst 6. Wer mehr
  will, stellt die Zahl je Auftrag von Hand ein, bis zur Zahl der Kerne, auch während er läuft.
- Laufen mehrere Aufträge, teilen sie sich die Kerne, vor jeder Portion neu bestimmt. Von Hand
  eingestellte Zahlen gelten unverändert. Jeder Auftrag hat seinen eigenen Pool: Ein
  gemeinsames Kontingent würde blockiert, wenn Threads auf eine langsame Platte warten.
- Schreiben: SQLite lässt immer nur einen schreiben. Eine Sperre im Programm verteilt es
  der Reihe nach, auch an die Änderungen des Benutzers. Sie gilt nur für einen einzelnen
  Versuch, und Warten lässt sich abbrechen. Die Meldung „Ein anderes Programm schreibt“
  wird neutral gefasst.
- `nextTasks` liest in kleinen Schritten, sonst blockieren die offenen Dateien des
  einen Mediums das Schreiben des anderen.
- Dateien, die das Programm vielleicht zum Absturz brachten, werden allein gelesen,
  künftig wirklich allein im ganzen Programm. Sonst fällt der Verdacht auf die falsche.
- Die Nummer in `.thumbarium-id` vergibt immer nur ein Auftrag zugleich, sonst verlieren
  Original und Kopie beide ihre Nummer.
- Ein Auftrag, dessen Laufwerk fehlt, gibt seinen Platz frei und stellt sich danach mit
  neu bestimmtem Laufwerk wieder an. Gesucht wird gemeinsam und nur, wenn ein Laufwerk
  dazukommt, damit die Suche nicht die anderen Platten stört.

### Dasselbe Laufwerk?

- macOS: über die IORegistry bis zum physischen Gerät. Der Name `diskN` reicht
  nicht, APFS legt eigene Nummern an. Ob es eine SSD ist, wird dort
  schon gelesen; manche USB-Gehäuse sagen es nicht und gelten dann als Festplatte.
- Windows: `IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS`, für CDs die Gerätenummer mit Gerätetyp.
- Linux: `/sys/class/block`, bei LVM, LUKS und RAID über `slaves/`.
- Alle Netzlaufwerke zählen zusammen als eines, weil ein NAS unter mehreren Namen
  erscheinen kann.
- Lässt sich das Laufwerk nicht bestimmen, wird gewartet.

## 3. Fenster „Aufträge“

- Eine Zeile je Auftrag: Medium, Zustand, Fortschritt, Restzeit, Pause oder Entfernen.
- „Alle anhalten“, „Alle fortsetzen“, Reihenfolge über „Nach oben“ und „Nach unten“.
- Die Statusleiste zeigt die Summe („2 laufen, 1 wartet“), ein Klick öffnet das Fenster.
- Ergebnisse stehen in der Zeile. Rückfragen kommen wirklich nacheinander, nennen das
  Medium und verschwinden mit ihrem Auftrag.
- Das Fenster öffnet sich von selbst erst ab dem zweiten Auftrag.

## 4. Beenden und Absturz

- Beenden startet nichts mehr, hält alle an und schließt nach dem letzten. Angefangene
  Medien lassen sich wie heute fortsetzen.
- Noch nicht begonnene Aufträge merkt sich das Programm in seinen Einstellungen, je
  Katalog. Das Format der Kataloge bleibt gleich.
- Beim nächsten Start laufen sie nicht von selbst weiter. Thumbarium weist auf sie hin und
  bietet „Fortsetzen“ an.

## Reihenfolge

1. Fehler aus Abschnitt 0 (erledigt)
2. Auftragsverwaltung mit reiner Warteschlange (erledigt)
3. Fenster „Aufträge“ (erledigt)
4. Paralleles Einlesen: Laufwerke erkennen, Threads teilen, Schreiben regeln (erledigt)
5. Tests, automatisch bisher Parallelität, gleiches Laufwerk, fehlendes Medium und Beenden; von Hand noch: zwei Medien parallel, dasselbe Laufwerk, CD beim Warten gewechselt, Abziehen,
   zwei Kopien mit gleicher `.thumbarium-id`, Beenden, Absturz bei zwei Aufträgen

## Messung: wie viele Threads?

Ein Einlesen von der internen SSD, M4 Pro mit 14 Kernen (10 schnelle, 4 sparsame), künstliche
Testdateien. Filme brauchen je Thread zusätzlich zwei zum Dekodieren.

| Threads | 480 Fotos (24 MP) | Speicher | 26 Filme (1080p) | Speicher |
|---|---|---|---|---|
| 4 | 8,2 s | 138 MB | 38,6 s | 168 MB |
| 6 (bis 0.3) | 5,5 s | 183 MB | 30,3 s | 237 MB |
| 10 | 3,6 s | 275 MB | 25,2 s | 369 MB |
| 14 | 3,2 s | 389 MB | 24,9 s | 501 MB |

Auf CDs bleibt es bei einem Leser. Auf Festplatten und im Netz bremst das Laufwerk, dort sind
mehr als 6 Threads nicht gemessen und bleiben vorerst die Grenze.
