<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **Sally is nu een bestandsbeheerder voor Windows, Linux en macOS.** Sally draait native op Linux (x64 en ARM64) en op Macs met Apple silicon, met dezelfde kern als op Windows: de twee panelen en tabbladen, de bediening met het toetsenbord, Zoeken, de viewers, de configuratie en het opdrachtenpalet.
- **Twee productlijnen, die voorlopig naast elkaar worden uitgebracht:** **Sally**, de native Windows-versie, en **Sally Qt**, voor Linux, macOS en Windows. Sally Qt is in de alfafase en nog in ontwikkeling; Sally voor Windows blijft de versie om op te vertrouwen.
- Op Linux en macOS kunnen de archiefplug-ins ZIP, 7-Zip, RAR, TAR, ARJ, LHA, ISO, CHM, MIME, OLE, PAK en FAT-schijfkopieën openen, uitpakken en inpakken, vergelijkt de plug-in Bestand Vergelijker bestanden en toont SchijfMap wat de ruimte in een map inneemt. Plug-ins die op Windows-diensten zijn gebouwd (FTP, Register Editor, Herstellen, Netwerk, de afbeeldings- en mediaviewers en andere) zijn er nog niet.
- Linux: één zelfstandige map; pak deze uit en start `./sally-qt` op Ubuntu 24.04, Fedora 40, Debian 13 of nieuwer, onder X11 of XWayland.
- macOS: `Sally.app` voor Apple silicon. Sally behoudt de Ctrl-sneltoetsen zoals op Windows en Linux, en gebruikt Finder om bestanden te openen, hun locatie te tonen en hun eigenschappen weer te geven.
- Alle talen staan nu in gedeelde catalogi die worden gelezen door Sally, de plug-ins en de versies voor Linux en macOS.
- Sally spreekt Arabisch als dertiende taal, op Windows, Linux en macOS. De indeling leest nog van links naar rechts; de indeling van rechts naar links volgt later.
- Hersteld: de eerste start na enige tijd kon tot een minuut blijven hangen op “configuratie wordt van register gelezen...”. Sally opent bij het starten niet langer elke plug-in om de opdrachten ervan te lezen.
- Hersteld: bestanden met extensies van acht tekens of meer (zoals `.sas7bdat`) toonden soms het algemene pictogram in plaats van hun eigen pictogram.
- Hersteld: de plug-in FTP Client werd niet geladen op Windows dat was ingesteld op UTF-8 voor wereldwijde taalondersteuning, of op Chinees of Koreaans.
- Hersteld: de kolom Pad in het venster Zoeken werd erg smal geopend, en bij het verbreden verschenen strepen in de resultaten.
