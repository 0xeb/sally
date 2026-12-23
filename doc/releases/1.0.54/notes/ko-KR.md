<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **Sally가 이제 Windows, Linux, macOS용 파일 관리자가 되었습니다.** Linux(x64 및 ARM64)와 Apple silicon 기반 Mac에서 네이티브로 실행되며, Windows와 같은 코어를 사용합니다. 이중 패널과 탭, 키보드 중심 작업 방식, 찾기, 뷰어, 설정, 명령 팔레트가 모두 같습니다.
- **두 제품군을 당분간 나란히 출시합니다:** 네이티브 Windows 릴리스인 **Sally**와 Linux, macOS, Windows용 **Sally Qt**입니다. Sally Qt는 알파 단계이며 아직 개발 중입니다. 믿고 사용할 수 있는 제품은 여전히 Windows용 Sally입니다.
- Linux와 macOS에서는 압축 파일 플러그인으로 ZIP, 7-Zip, RAR, TAR, ARJ, LHA, ISO, CHM, MIME, OLE, PAK 및 FAT 디스크 이미지를 열고, 추출하고, 압축할 수 있습니다. 파일 비교기로 파일을 비교하고, DiskMap으로 폴더 공간을 무엇이 차지하는지 확인할 수 있습니다. Windows 서비스를 기반으로 하는 플러그인(FTP, 레지스트리 편집기, 삭제 취소, 네트워크, 이미지 및 미디어 뷰어 등)은 아직 제공되지 않습니다.
- Linux: 독립된 폴더 하나로 제공됩니다. 압축을 풀고 Ubuntu 24.04, Fedora 40, Debian 13 이상의 X11 또는 XWayland 환경에서 `./sally-qt`를 실행하세요.
- macOS: Apple silicon용 `Sally.app`입니다. Sally는 Windows 및 Linux와 마찬가지로 Ctrl 단축키를 그대로 사용하며, 파일 열기, 파일 위치 표시, 파일 속성 보기는 Finder를 통해 수행합니다.
- 이제 모든 언어가 공유 카탈로그에 담기며, Sally와 플러그인, Linux 및 macOS 빌드가 이 카탈로그를 읽습니다.
- Sally가 13번째 언어로 아랍어를 지원하며, Windows, Linux, macOS에서 사용할 수 있습니다. 화면 배치는 아직 왼쪽에서 오른쪽 방향이며, 오른쪽에서 왼쪽 방향의 레이아웃은 추후 제공됩니다.
- 한동안 시간이 지난 뒤 처음 시작할 때 “레지스트리에서 설정을 읽는 중...” 단계에서 최대 1분까지 걸리던 문제를 수정했습니다. 이제 Sally는 시작하는 동안 명령을 읽기 위해 모든 플러그인을 열지 않습니다.
- 확장명이 8자 이상인 파일(예: `.sas7bdat`)에 고유 아이콘 대신 일반 아이콘이 표시되는 경우가 있던 문제를 수정했습니다.
- 세계 언어 지원을 위해 UTF-8을 사용하도록 설정했거나 중국어 또는 한국어로 설정한 Windows에서 FTP 클라이언트 플러그인이 로드되지 않던 문제를 수정했습니다.
- 찾기의 경로 열이 매우 좁게 열리고, 열을 넓히는 동안 결과에 줄무늬가 나타나던 문제를 수정했습니다.
