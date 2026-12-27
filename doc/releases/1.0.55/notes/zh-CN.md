<!-- SPDX-FileCopyrightText: 2026 Elias Bachaalany -->
<!-- SPDX-License-Identifier: GPL-2.0-or-later -->

- 借助 **WinSCP**，您现在可以在原生 Windows 版 Sally 以及适用于 Windows、Linux 和 macOS 的 Sally Qt 中使用 SFTP。您可以保存站点、将传输任务加入队列、比较和同步文件夹，也可以在工作时让远程文件夹自动保持最新状态。此版本仅支持 SFTP。
- 现在也可以在 Linux 和 macOS 上使用 **PictView**。按 F3 即可查看图片。Sally Qt 重启后仍会记住哪些文件应在查看器中打开。在 Windows 上，查看器现在会获得键盘焦点，工具栏大小也会随屏幕缩放比例调整。
- 在这三个系统上，只需按 Shift+F7 并输入 `smb://server/share` 或 `\\server\share` 即可打开网络共享。
- 在文件夹树中，按 Ctrl+Up 或 Ctrl+Down 可逐行滚动，选中项保持不变。这两个快捷键都可以重新指定。
- 在深色模式下，原生版 Sally 的文件面板现在也会使用深色滚动条。在 Windows 11 上，将指针移到滚动条上即可看到箭头。
- 缺陷报告程序会询问您当时在做什么，以及问题是否反复出现。请检查诊断信息和最近的操作，然后复制完整的公共报告并将其粘贴到 GitHub 问题中。私有压缩包会保留在您的计算机上。
- 更新时，您现在可以看到文件的安装进度。如果某个版本有多个软件包，Windows 版更新程序现在会使用与所选软件包对应的校验和文件。
- 从 1.0.55 版起，Sally Qt 可以使用已签名的软件包列表安装后续更新。“安装并重启”仅在支持期内可用。所有人仍可免费下载并手动安装更新。
