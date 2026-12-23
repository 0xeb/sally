<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **Sally este acum un manager de fișiere pentru Windows, Linux și macOS.** Rulează nativ pe Linux (x64 și ARM64) și pe calculatoarele Mac cu Apple silicon, pornind de la același nucleu ca pe Windows: panourile duble și filele, lucrul de la tastatură, căutarea, vizualizatoarele, configurarea și paleta de comenzi.
- **Două linii de produs, lansate în paralel în viitorul previzibil:** **Sally**, versiunea nativă pentru Windows, și **Sally Qt**, pentru Linux, macOS și Windows. Sally Qt este în stadiu alfa și încă în lucru; Sally pentru Windows rămâne varianta pe care vă puteți baza.
- Pe Linux și macOS, pluginurile de arhive deschid, dezarhivează și arhivează formatele ZIP, 7-Zip, RAR, TAR, ARJ, LHA, ISO, CHM, MIME, OLE, PAK și imaginile de disc FAT, pluginul Comparator de fișiere compară fișiere, iar DiskMap arată ce ocupă spațiul unui dosar. Pluginurile bazate pe servicii Windows (FTP, Editorul de registru, Recuperare, Rețea, vizualizatoarele de imagini și multimedia și altele) nu sunt încă disponibile.
- Linux: un singur dosar autonom; îl dezarhivați și rulați `./sally-qt` pe Ubuntu 24.04, Fedora 40, Debian 13 sau versiuni mai noi, pe X11 sau XWayland.
- macOS: `Sally.app` pentru Apple silicon. Sally își păstrează scurtăturile cu Ctrl, ca pe Windows și Linux, și folosește Finder pentru a deschide fișierele, a le arăta în dosarul lor și a le afișa proprietățile.
- Toate limbile se află acum în cataloage comune, citite de Sally, de pluginurile sale și de versiunile pentru Linux și macOS.
- Sally vorbește arabă, a treisprezecea sa limbă, pe Windows, Linux și macOS. Aspectul se citește încă de la stânga la dreapta; aspectul de la dreapta la stânga va veni mai târziu.
- Am corectat prima pornire după o perioadă mai lungă, care putea zăbovi până la un minut la mesajul „Citesc configuratia din registri...”: Sally nu mai deschide fiecare plugin pentru a-i citi comenzile în timpul pornirii.
- Am corectat afișarea ocazională a pictogramei generice în locul pictogramei proprii pentru fișierele cu extensii de opt sau mai multe caractere (cum ar fi `.sas7bdat`).
- Am corectat problema prin care pluginul Client FTP nu se încărca pe sistemele Windows configurate să folosească UTF-8 pentru suportul lingvistic la nivel mondial sau setate pe chineză ori coreeană.
- Am corectat coloana Cale din fereastra Căutare, care se deschidea foarte îngustă, și dungile care apăreau în rezultate la lărgirea ei.
