<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **Sally es ahora un gestor de archivos para Windows, Linux y macOS.** Funciona de forma nativa en Linux (x64 y ARM64) y en los Mac con Apple silicon, con el mismo núcleo que en Windows: los dos paneles y las pestañas, el manejo con el teclado, Buscar, los visores, la configuración y la paleta de comandos.
- **Dos líneas de producto, publicadas en paralelo en el futuro previsible:** **Sally**, la versión nativa para Windows, y **Sally Qt**, para Linux, macOS y Windows. Sally Qt está en fase alfa y aún en desarrollo; Sally para Windows sigue siendo la versión en la que confiar.
- En Linux y macOS, los plugins de archivos comprimidos abren, extraen y comprimen ZIP, 7-Zip, RAR, TAR, ARJ, LHA, ISO, CHM, MIME, OLE, PAK e imágenes de disco FAT, el plugin Comparador de ficheros compara ficheros, y Mapa del disco muestra qué ocupa el espacio de una carpeta. Los plugins basados en servicios de Windows (FTP, Editor del registro, Desborrado, Red, los visores de imágenes y multimedia, entre otros) aún no están disponibles.
- Linux: una única carpeta autónoma; descomprímala y ejecute `./sally-qt` en Ubuntu 24.04, Fedora 40, Debian 13 o versiones posteriores, con X11 o XWayland.
- macOS: `Sally.app` para Apple silicon. Sally mantiene sus atajos con Ctrl como en Windows y Linux, y usa el Finder para abrir ficheros, mostrar su ubicación y ver sus propiedades.
- Todos los idiomas residen ahora en catálogos compartidos que leen Sally, sus plugins y las versiones para Linux y macOS.
- Sally habla árabe, su decimotercer idioma, en Windows, Linux y macOS. La interfaz se sigue leyendo de izquierda a derecha; la disposición de derecha a izquierda llegará más adelante.
- Se corrigió que el primer inicio tras un tiempo tardara hasta un minuto en «Leyendo configuración del registro...»: Sally ya no abre todos los plugins para leer sus comandos durante el inicio.
- Se corrigió que los ficheros con extensiones de ocho caracteres o más (como `.sas7bdat`) mostraran a veces el icono genérico en lugar del suyo propio.
- Se corrigió que el plugin Cliente FTP no se cargara en Windows configurado para usar UTF-8 para la compatibilidad con idiomas de todo el mundo, o configurado en chino o coreano.
- Se corrigió que la columna Ruta de Buscar se abriera muy estrecha y que aparecieran franjas en los resultados al ensancharla.
