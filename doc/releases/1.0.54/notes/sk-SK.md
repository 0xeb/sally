<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **Sally je teraz správca súborov pre Windows, Linux a macOS.** Beží natívne na Linuxe (x64 a ARM64) a na počítačoch Mac s Apple silicon a vychádza z rovnakého jadra ako vo Windows: dva panely a karty, ovládanie z klávesnice, vyhľadávanie, prehliadače, konfigurácia a paleta príkazov.
- **Dve línie, ktoré budú v dohľadnom čase vychádzať súbežne:** **Sally**, natívne vydanie pre Windows, a **Sally Qt** pre Linux, macOS a Windows. Sally Qt je vo fáze alfa a stále sa na nej pracuje; spoľahlivou voľbou zostáva Sally pre Windows.
- Na Linuxe a macOS pluginy pre archívy otvárajú, extrahujú a komprimujú ZIP, 7-Zip, RAR, TAR, ARJ, LHA, ISO, CHM, MIME, OLE, PAK a obrazy diskov FAT, Porovnanie súborov porovnáva súbory a Mapa disku ukazuje, čo zaberá miesto v priečinku. Pluginy postavené na službách Windows (FTP, Editor registra, Obnovenie súborov a adresárov, Sieť, prehliadače obrázkov a multimédií a ďalšie) zatiaľ nie sú k dispozícii.
- Linux: jeden samostatný priečinok; stačí ho rozbaliť a spustiť `./sally-qt` v systémoch Ubuntu 24.04, Fedora 40, Debian 13 alebo novších, v X11 alebo XWayland.
- macOS: `Sally.app` pre Apple silicon. Sally si zachováva klávesové skratky s Ctrl ako vo Windows a Linuxe a súbory otvára, ukazuje v priečinku a zobrazuje ich vlastnosti pomocou aplikácie Finder.
- Všetky jazyky sú teraz uložené v zdieľaných katalógoch, ktoré číta Sally, jej pluginy aj verzie pre Linux a macOS.
- Sally ovláda arabčinu, svoj trinásty jazyk, vo Windows, Linuxe aj macOS. Rozloženie zatiaľ zostáva zľava doprava; rozloženie sprava doľava príde neskôr.
- Opravené prvé spustenie po dlhšom čase, ktoré sa mohlo až na minútu zastaviť na hlásení „Prebieha čítanie konfigurácie z registra...“: Sally pri spúšťaní už neotvára každý plugin, aby načítala jeho príkazy.
- Opravené občasné zobrazovanie všeobecnej ikony namiesto vlastnej ikony pri súboroch s príponou s ôsmimi a viac znakmi (napríklad `.sas7bdat`).
- Opravené, že sa plugin FTP klient nenačítal vo Windows, ktoré používajú UTF-8 na celosvetovú jazykovú podporu alebo sú nastavené na čínštinu či kórejčinu.
- Opravené, že sa stĺpec Cesta v okne Vyhľadať súbory a adresáre otváral veľmi úzky a že sa pri jeho rozširovaní vo výsledkoch objavovali pruhy.
