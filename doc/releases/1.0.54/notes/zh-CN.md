<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- **Sally 现已成为适用于 Windows、Linux 和 macOS 的文件管理器。** 它可在 Linux（x64 和 ARM64）以及搭载 Apple silicon 的 Mac 上原生运行，并与 Windows 版共用同一核心：双面板与标签页、键盘操作方式、查找、查看器、配置以及命令面板。
- **两条产品线，在可预见的将来并行发布：** **Sally** 是原生 Windows 版本，**Sally Qt** 适用于 Linux、macOS 和 Windows。Sally Qt 处于 Alpha 阶段，仍在开发中；Windows 版 Sally 依然是值得信赖的版本。
- 在 Linux 和 macOS 上，压缩包插件可以打开、解压和打包 ZIP、7-Zip、RAR、TAR、ARJ、LHA、ISO、CHM、MIME、OLE、PAK 以及 FAT 磁盘镜像，“文件比较器”可比较文件，“磁盘映像”（DiskMap）可显示文件夹的空间被哪些内容占用。依赖 Windows 服务的插件（FTP、“注册表编辑器”、“取消删除”、“网络”、图像和媒体查看器等）暂不可用。
- Linux：单个独立文件夹；解压后即可在 Ubuntu 24.04、Fedora 40、Debian 13 或更高版本上运行 `./sally-qt`，支持 X11 或 XWayland。
- macOS：适用于 Apple silicon 的 `Sally.app`。Sally 保留与 Windows 和 Linux 相同的 Ctrl 快捷键，并借助 Finder 打开文件、显示文件所在位置以及查看文件属性。
- 所有语言现在都存放在共享的语言目录文件中，由 Sally、其插件以及 Linux 和 macOS 版本读取。
- Sally 现已支持阿拉伯语，这是它的第十三种语言，适用于 Windows、Linux 和 macOS。界面布局目前仍为从左到右；从右到左的布局将在以后提供。
- 修复了隔一段时间后首次启动时，在“正在从注册表读取配置...”阶段停留长达一分钟的问题：Sally 启动时不再为了读取命令而逐一打开每个插件。
- 修复了扩展名为八个或更多字符的文件（例如 `.sas7bdat`）有时显示通用图标而非其自身图标的问题。
- 修复了“FTP 客户端”插件在设置为使用 UTF-8 提供全球语言支持或设置为中文、韩语的 Windows 上无法加载的问题。
- 修复了“查找”的“路径”列打开时过窄，以及拉宽该列时结果中出现条纹的问题。
