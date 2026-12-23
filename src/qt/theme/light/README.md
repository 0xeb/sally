<!-- SPDX-FileCopyrightText: Wine Project Authors -->
<!-- SPDX-License-Identifier: LGPL-2.1-or-later -->

# Wine's light visual style

The settings (`light.ini`) and bitmaps (`*.bmp`) here are the Button, ComboBox, Edit, ScrollBar, Spin,
Status, Header, ListView, Toolbar, DatePicker, TreeView, Explorer::TreeView and Tab parts of Wine 11.0's `light.msstyles`, extracted from its resources (96 DPI
images; the parts choosing an image by size keep every size), and the message box icons (`oic_*.ico`)
from Wine 11.0's `user32.dll`. On Linux the Qt frontend draws its
dialog controls and scroll bars with them through `src/common/ui/ThemeImage.*`, so they look as
native Sally does under Wine.

They keep Wine's license, the GNU Lesser General Public License version 2.1 or later
(`doc/license/license_lgpl21.txt`; `doc/third_party.txt`).

Source: the `.ini` sections of these classes and every bitmap they name, from `<wine>/lib/wine/x86_64-windows/light.msstyles`, and the `OIC_*` icons from `<wine>/lib/wine/x86_64-windows/user32.dll`.
