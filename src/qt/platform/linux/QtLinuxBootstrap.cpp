// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtLinuxBootstrap.h"
#include "common/ui/ToolTipSpec.h"

#include "../../app/QtLifecycleTrace.h"
#include "../../mainwindow/QtMainFrameSpec.h"

#include <QGuiApplication>
#include <QPointer>
#include <QWidget>
#include <QWindow>

#include <unistd.h>

namespace sally::qt
{
QtLinuxBootstrap::QtLinuxBootstrap(QtLifecycleTrace& trace)
    : trace_(trace)
{
    trace_.Add("platform.bootstrap.begin");
    runningAsAdministrator_ = geteuid() == 0;
    trace_.Add("platform.bootstrap.ready");
}

QtLinuxBootstrap::~QtLinuxBootstrap()
{
    trace_.Add("platform.bootstrap.cleanup.begin");
    trace_.Add("platform.bootstrap.cleanup.end");
}

bool QtLinuxBootstrap::IsReady() const
{
    return true;
}

std::int32_t QtLinuxBootstrap::ErrorCode() const
{
    return 0;
}

MainFramePaletteColors QtLinuxBootstrap::MainFramePalette(QtMainFrameTheme theme) const
{
    if (theme == QtMainFrameTheme::Dark)
    {
        return MainFrameDarkPalette;
    }
    return {{245, 245, 245}, {166, 166, 166}, {255, 255, 255}, {245, 245, 245}};
}

MenuBarPaletteColors QtLinuxBootstrap::MenuBarPalette(QtMainFrameTheme theme) const
{
    if (theme == QtMainFrameTheme::Dark)
    {
        return MenuBarDarkPalette;
    }
    return {{245, 245, 245}, {0, 0, 0}, {48, 150, 250}, {255, 255, 255}};
}

FileListColors QtLinuxBootstrap::FileListPalette(QtMainFrameTheme theme) const
{
    if (theme == QtMainFrameTheme::Dark)
    {
        return FileListDarkColors;
    }
    return FileListLightColors({255, 255, 255}, {0, 0, 0});
}

StatusLineCaptionColors QtLinuxBootstrap::CaptionPalette(QtMainFrameTheme theme) const
{
    if (theme == QtMainFrameTheme::Dark)
    {
        return StatusLineDarkCaption;
    }
    return StatusLineLightCaption({50, 150, 250}, {0, 0, 0}, {128, 128, 128}, {200, 200, 200});
}

std::vector<std::string> QtLinuxBootstrap::Utf8Arguments(int argc, char* argv[])
{
    std::vector<std::string> arguments;
    for (int i = 0; i < argc; i++)
    {
        arguments.emplace_back(argv[i] != nullptr ? argv[i] : "");
    }
    return arguments;
}

int QtLinuxBootstrap::VerticalScrollBarWidth() const
{
    return 17;
}

int QtLinuxBootstrap::HorizontalScrollBarHeight() const
{
    return 17;
}

QtToolTipLook QtLinuxBootstrap::ToolTipLook(QtMainFrameTheme theme) const
{
    QtToolTipLook look;
    look.font.face = L"Tahoma";
    look.font.pixelSize = 11;
    look.font.weight = 400;
    const bool dark = theme == QtMainFrameTheme::Dark;
    look.border = {158, 158, 158};
    look.background = dark ? ToolTipDarkBackground : SalRgb{255, 255, 255};
    look.text = dark ? ToolTipDarkText : SalRgb{0, 0, 0};
    look.cursorHeight = 21;
    look.doubleClickTime = 500;
    return look;
}

QtMenuFontSpec QtLinuxBootstrap::EnvFont() const
{
    QtMenuFontSpec font;
    font.face = L"Tahoma";
    font.pixelSize = 11;
    font.weight = 400;
    return font;
}

QtMenuFontSpec QtLinuxBootstrap::MenuFont() const
{
    QtMenuFontSpec font;
    font.face = L"Tahoma";
    font.pixelSize = 11;
    font.weight = 400;
    return font;
}

bool QtLinuxBootstrap::KeyboardCuesAlwaysVisible() const
{
    return true;
}

unsigned QtLinuxBootstrap::WheelScrollChars() const
{
    return 3;
}

SalRgb QtLinuxBootstrap::HotLight() const
{
    return {48, 150, 250};
}

bool QtLinuxBootstrap::IsRunningAsAdministrator() const
{
    return runningAsAdministrator_;
}

bool QtLinuxBootstrap::FinalizeMainFrame(std::uintptr_t nativeWindow, const QtMainFrameSpec& spec)
{
    (void)spec;
    const QString platform = QGuiApplication::platformName();
    if (platform == "minimal" || platform == "offscreen")
    {
        static QPointer<QWindow> active;
        QObject::connect(qApp, &QGuiApplication::focusWindowChanged, qApp, [](QWindow* focus) {
            if (focus == nullptr || focus->type() != Qt::ToolTip)
                active = focus;
            else if (active != nullptr)
                active->requestActivate();
        });
    }
    return QWidget::find(static_cast<WId>(nativeWindow)) != nullptr;
}

bool QtLinuxBootstrap::ApplyMainFramePlacement(std::uintptr_t nativeWindow, const QtMainFrameSpec& spec)
{
    if (!spec.usePhysicalNormalRect)
    {
        return true;
    }

    QWidget* window = QWidget::find(static_cast<WId>(nativeWindow));
    if (window == nullptr)
    {
        return false;
    }

    const int decorationWidth = window->frameGeometry().width() - window->width();
    const int decorationHeight = window->frameGeometry().height() - window->height();
    window->move(spec.normalRect.left, spec.normalRect.top);
    window->resize(spec.normalRect.Width() - decorationWidth, spec.normalRect.Height() - decorationHeight);
    if (spec.topmost)
    {
        window->setWindowFlag(Qt::WindowStaysOnTopHint, true);
    }
    return true;
}
}
