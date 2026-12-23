# Thumbarium

*Thumbarium is an offline catalogue for photos and films. It reads CDs, DVDs,
hard disks and folders, stores thumbnails in one portable database file and
shows them even when the disk is not connected. Qt 6, for Windows, macOS
(Apple Silicon) and Linux. The documentation is in German.*

> **Status:** in Entwicklung, noch nicht für den Alltag geeignet. Developed
> with the help of Claude (an AI assistant by Anthropic). Use at your own risk.

Thumbarium ist ein Medienkatalog im Stil von ThumbsPlus:

- Fotos mit Thumbnails, Filme mit Vorschaubildern, PDFs mit ihrer ersten Seite
- alles in einer einzigen Katalogdatei (`*.thumbarium`, SQLite), die man
  kopieren und mitnehmen kann
- auf Wunsch mit Passwort: Bilder und persönliche Angaben (Kamera, Ort, Titel und
  Autor) werden dann verschlüsselt, Datei- und Ordnernamen bleiben lesbar
- komplett offline, kein Netzwerkzugriff
- die Originale werden nur gelesen, nie verändert

## Bauen

Wer selbst bauen möchte, findet in [docs/BUILD.md](docs/BUILD.md) alle nötigen
Werkzeuge und Bibliotheken mit Versionen und Links.

## Herkunft

Thumbarium ist aus dem „Collector“ des Projekts EMPIS (*Electronic Mail and
Personal Information System*) von 2015 hervorgegangen.

## Lizenz

GPL-3.0-or-later, siehe [LICENSE](LICENSE). Fremdbestandteile stehen in
[THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
