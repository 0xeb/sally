<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **Sally ist jetzt ein Dateimanager für Windows, Linux und macOS.** Sally läuft nativ unter Linux (x64 und ARM64) und auf Macs mit Apple silicon, mit demselben Kern wie unter Windows: die beiden Dateifenster und Tabs, die Bedienung per Tastatur, die Suche, die Betrachter, die Konfiguration und die Befehlspalette.
- **Zwei Produktlinien, die auf absehbare Zeit nebeneinander erscheinen:** **Sally**, die native Windows-Version, und **Sally Qt** für Linux, macOS und Windows. Sally Qt befindet sich im Alpha-Stadium und ist noch in Arbeit; Sally für Windows bleibt die Version, auf die Sie sich verlassen können.
- Unter Linux und macOS öffnen, entpacken und packen die Archiv-Plugins ZIP, 7-Zip, RAR, TAR, ARJ, LHA, ISO, CHM, MIME, OLE, PAK und FAT-Datenträgerabbilder, das Plugin Dateivergleich vergleicht Dateien, und DiskMap zeigt, was den Platz in einem Ordner belegt. Plugins, die auf Windows-Diensten aufbauen (FTP, Registrierungs-Editor, Wiederherstellen, Netzwerk, die Bild- und Medienbetrachter und weitere), sind noch nicht verfügbar.
- Linux: ein einziger, eigenständiger Ordner; entpacken Sie ihn und starten Sie `./sally-qt` unter Ubuntu 24.04, Fedora 40, Debian 13 oder neuer, unter X11 oder XWayland.
- macOS: `Sally.app` für Apple silicon. Sally behält die Ctrl-Tastenkürzel wie unter Windows und Linux bei und nutzt den Finder zum Öffnen von Dateien, zum Anzeigen ihres Speicherorts und für ihre Eigenschaften.
- Alle Sprachen liegen jetzt in gemeinsamen Katalogen, die Sally, die Plugins und die Versionen für Linux und macOS lesen.
- Sally spricht jetzt auch Arabisch, die dreizehnte Sprache, unter Windows, Linux und macOS. Die Oberfläche verläuft weiterhin von links nach rechts; das Layout von rechts nach links folgt später.
- Behoben: Der erste Start nach längerer Zeit konnte bei „Lese die Konfiguration aus der Registrierung...“ bis zu einer Minute dauern. Sally öffnet beim Start nicht mehr jedes Plugin, um dessen Befehle zu lesen.
- Behoben: Dateien mit Erweiterungen aus acht oder mehr Zeichen (etwa `.sas7bdat`) zeigten manchmal das allgemeine Symbol statt ihres eigenen.
- Behoben: Das Plugin FTP-Client wurde nicht geladen, wenn Windows für die weltweite Sprachunterstützung UTF-8 verwendete oder auf Chinesisch oder Koreanisch eingestellt war.
- Behoben: Die Spalte Pfad im Suchfenster war beim Öffnen sehr schmal, und beim Verbreitern erschienen Streifen in den Ergebnissen.
