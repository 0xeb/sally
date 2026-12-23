<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **Sally est désormais un gestionnaire de fichiers pour Windows, Linux et macOS.** Il fonctionne nativement sous Linux (x64 et ARM64) et sur les Mac avec Apple silicon, avec le même cœur que sous Windows : les deux panneaux et les onglets, l’utilisation au clavier, la fonction Rechercher, les visualiseurs, la configuration et la palette de commandes.
- **Deux lignes de produits, publiées côte à côte dans un avenir prévisible :** **Sally**, la version native pour Windows, et **Sally Qt**, pour Linux, macOS et Windows. Sally Qt est en version alpha et encore en cours de développement ; Sally pour Windows reste la version sur laquelle compter.
- Sous Linux et macOS, les plugins d’archives ouvrent, extraient et compactent ZIP, 7-Zip, RAR, TAR, ARJ, LHA, ISO, CHM, MIME, OLE, PAK et les images disque FAT, le plugin Comparateur de fichiers compare des fichiers, et DiskMap montre ce qui occupe l’espace d’un dossier. Les plugins qui reposent sur des services Windows (FTP, Éditeur de registre, Récupération, Réseau, les visualiseurs d’images et de médias, entre autres) ne sont pas encore disponibles.
- Linux : un seul dossier autonome ; décompressez-le et lancez `./sally-qt` sous Ubuntu 24.04, Fedora 40, Debian 13 ou version ultérieure, sous X11 ou XWayland.
- macOS : `Sally.app` pour Apple silicon. Sally conserve ses raccourcis Ctrl comme sous Windows et Linux, et utilise le Finder pour ouvrir les fichiers, afficher leur emplacement et montrer leurs propriétés.
- Toutes les langues résident désormais dans des catalogues partagés, lus par Sally, ses plugins et les versions Linux et macOS.
- Sally parle arabe, sa treizième langue, sous Windows, Linux et macOS. L’interface se lit encore de gauche à droite ; la disposition de droite à gauche viendra plus tard.
- Correction du premier démarrage après un certain temps, qui pouvait rester jusqu’à une minute sur « Lecture de la configuration dans le registre... » : Sally n’ouvre plus chaque plugin pour lire ses commandes pendant le démarrage.
- Correction de l’icône générique qui s’affichait parfois à la place de l’icône propre des fichiers dont l’extension compte huit caractères ou plus (comme `.sas7bdat`).
- Correction du plugin Client FTP, qui ne se chargeait pas lorsque Windows était configuré pour utiliser UTF-8 pour la prise en charge des langues du monde entier, ou réglé sur le chinois ou le coréen.
- Correction de la colonne Chemin d’accès de la fenêtre Rechercher, qui s’ouvrait très étroite, et des bandes qui apparaissaient dans les résultats lors de son élargissement.
