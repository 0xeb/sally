<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **A Sally mostantól Windows, Linux és macOS rendszeren működő fájlkezelő.** Natívan fut Linux (x64 és ARM64) rendszeren és Apple silicon processzoros Mac gépeken, ugyanarra a magra épülve, mint Windows alatt: a két panel és a lapok, a billentyűzetes kezelés, a keresés, a megjelenítők, a beállítások és a parancspaletta.
- **Két termékvonal, amelyek a belátható jövőben párhuzamosan jelennek meg:** a **Sally**, a natív Windows-kiadás, és a **Sally Qt** Linux, macOS és Windows rendszerre. A Sally Qt alfa állapotú, és fejlesztése folyamatban van; a megbízható választás továbbra is a Sally Windows-változata.
- Linux és macOS rendszeren az archívumkezelő bővítmények megnyitják, kibontják és tömörítik a ZIP, 7-Zip, RAR, TAR, ARJ, LHA, ISO, CHM, MIME, OLE és PAK formátumokat, valamint a FAT lemezképeket, a Fájl összehasonlító összehasonlítja a fájlokat, a DiskMap pedig megmutatja, mi foglalja a helyet egy mappában. A Windows szolgáltatásaira épülő bővítmények (FTP, Rendszerleíró-adatbázis szerkesztő, Visszaállítás, Hálózat, a kép- és médiamegjelenítők és mások) egyelőre nem érhetők el.
- Linux: egyetlen önálló mappa; csak ki kell csomagolni, és futtatni a `./sally-qt` parancsot Ubuntu 24.04, Fedora 40, Debian 13 vagy újabb rendszeren, X11 vagy XWayland alatt.
- macOS: `Sally.app` Apple silicon processzorokhoz. A Sally megtartja a Ctrl billentyűs gyorsbillentyűit, ahogy Windows és Linux alatt, és a Finder segítségével nyitja meg a fájlokat, mutatja meg őket a mappájukban és jeleníti meg a tulajdonságaikat.
- Minden nyelv mostantól közös katalógusokban található, amelyeket a Sally, a bővítményei, valamint a Linux és macOS változatok olvasnak.
- A Sally Windows, Linux és macOS rendszeren arabul is beszél; ez a tizenharmadik nyelve. Az elrendezés egyelőre továbbra is balról jobbra halad; a jobbról balra haladó elrendezés később érkezik.
- Javítottuk a hosszabb idő utáni első indítást, amely akár egy percig is elakadhatott a „Beállítások beolvasása...” üzenetnél: a Sally indításkor már nem nyitja meg az összes bővítményt a parancsaik beolvasásához.
- Javítottuk, hogy a nyolc- vagy többkarakteres kiterjesztésű fájlok (például `.sas7bdat`) néha a saját ikonjuk helyett az általános ikonnal jelentek meg.
- Javítottuk, hogy az FTP kliens bővítmény nem töltődött be olyan Windows rendszeren, amely a világszintű nyelvi támogatáshoz az UTF-8 kódolást használja, vagy kínai, illetve koreai nyelvre van beállítva.
- Javítottuk, hogy a Keresés ablak Elérési út oszlopa nagyon keskenyen nyílt meg, és szélesítése közben csíkok jelentek meg az eredménylistában.
