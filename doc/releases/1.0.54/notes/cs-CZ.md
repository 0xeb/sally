<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **Sally je nyní správce souborů pro Windows, Linux a macOS.** Běží nativně na Linuxu (x64 a ARM64) a na počítačích Mac s Apple silicon a vychází ze stejného jádra jako ve Windows: dva panely a karty, ovládání z klávesnice, vyhledávání, prohlížeče, konfigurace a paleta příkazů.
- **Dvě řady, které budou v dohledné době vydávány souběžně:** **Sally**, nativní vydání pro Windows, a **Sally Qt** pro Linux, macOS a Windows. Sally Qt je ve fázi alfa a stále se na ní pracuje; spolehlivou volbou zůstává Sally pro Windows.
- Na Linuxu a macOS pluginy pro archivy otevírají, extrahují a komprimují ZIP, 7-Zip, RAR, TAR, ARJ, LHA, ISO, CHM, MIME, OLE, PAK a obrazy disků FAT, Porovnání souborů porovnává soubory a Mapa disku ukazuje, co zabírá místo ve složce. Pluginy postavené na službách Windows (FTP, Editor registru, Obnovení souborů a adresářů, Síť, prohlížeče obrázků a multimédií a další) zatím k dispozici nejsou.
- Linux: jedna samostatná složka; stačí ji rozbalit a spustit `./sally-qt` v systémech Ubuntu 24.04, Fedora 40, Debian 13 nebo novějších, v X11 nebo XWayland.
- macOS: `Sally.app` pro Apple silicon. Sally si zachovává klávesové zkratky s Ctrl jako ve Windows a Linuxu a soubory otevírá, ukazuje ve složce a zobrazuje jejich vlastnosti pomocí aplikace Finder.
- Všechny jazyky jsou nyní uloženy ve sdílených katalozích, které čte Sally, její pluginy i verze pro Linux a macOS.
- Sally umí arabštinu, svůj třináctý jazyk, ve Windows, Linuxu i macOS. Rozvržení zatím zůstává zleva doprava; rozvržení zprava doleva přijde později.
- Opraveno první spuštění po delší době, které se mohlo až na minutu zastavit na hlášení „Probíhá čtení konfigurace z registru...“: Sally už při spouštění neotevírá každý plugin, aby načetla jeho příkazy.
- Opraveno občasné zobrazování obecné ikony místo vlastní ikony u souborů s příponou o osmi a více znacích (například `.sas7bdat`).
- Opraveno, že se plugin FTP klient nenačítal ve Windows, která používají UTF-8 pro celosvětovou jazykovou podporu nebo jsou nastavena na čínštinu či korejštinu.
- Opraveno, že se sloupec Cesta v okně Vyhledat soubory a adresáře otevíral velmi úzký a že se při jeho rozšiřování ve výsledcích objevovaly pruhy.
