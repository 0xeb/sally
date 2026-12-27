// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

// The desktop a plugin's windows ask on macOS (QtPluginDesktop.h): the screen through ScreenCaptureKit (the user allows
// it once, in the Privacy settings), a key of the whole desktop through Carbon's hot keys, the wallpaper through
// NSWorkspace, and AppKit's print panel as the printer's setup.

#include "QtPluginDesktop.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPrinter>

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

#import <AppKit/AppKit.h>
#import <Carbon/Carbon.h>
#import <ScreenCaptureKit/ScreenCaptureKit.h>

namespace sally::qt
{
namespace
{
// --- the screen
struct FrontWindow
{
    CGRect bounds{};
    bool found = false;
};
// the foreground window of the active application, front to back as the window server lists them; 'application': the
// largest of its windows the foreground one lies over (a dialog's own main window)
FrontWindow ForegroundWindow(bool application)
{
    FrontWindow front;
    const pid_t active = NSWorkspace.sharedWorkspace.frontmostApplication.processIdentifier;
    NSArray* windows = CFBridgingRelease(
        CGWindowListCopyWindowInfo(kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID));
    for (NSDictionary* window in windows)
    {
        if ([window[(__bridge NSString*)kCGWindowOwnerPID] intValue] != active || [window[(__bridge NSString*)kCGWindowAlpha] doubleValue] <= 0)
            continue;
        const int layer = [window[(__bridge NSString*)kCGWindowLayer] intValue];
        CGRect bounds{};
        if (layer < kCGNormalWindowLevel || layer > kCGModalPanelWindowLevel ||
            !CGRectMakeWithDictionaryRepresentation((__bridge CFDictionaryRef)window[(__bridge NSString*)kCGWindowBounds], &bounds) ||
            bounds.size.width < 2 || bounds.size.height < 2)
            continue;
        if (!front.found)
            front = {bounds, true};
        else if (application && CGRectIntersectsRect(front.bounds, bounds) &&
                 bounds.size.width * bounds.size.height > front.bounds.size.width * front.bounds.size.height)
            front.bounds = bounds;
        if (!application)
            break;
    }
    return front;
}

QImage PictureOf(CGImageRef image)
{
    const int cx = static_cast<int>(CGImageGetWidth(image)), cy = static_cast<int>(CGImageGetHeight(image));
    QImage picture(cx, cy, QImage::Format_ARGB32_Premultiplied);
    if (picture.isNull())
        return picture;
    picture.fill(Qt::black);
    CGColorSpaceRef colors = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef context = CGBitmapContextCreate(picture.bits(), static_cast<size_t>(cx), static_cast<size_t>(cy), 8,
                                                 static_cast<size_t>(picture.bytesPerLine()), colors,
                                                 static_cast<uint32_t>(kCGImageAlphaPremultipliedFirst) | kCGBitmapByteOrder32Host);
    CGColorSpaceRelease(colors);
    if (context == nullptr)
        return QImage();
    CGContextDrawImage(context, CGRectMake(0, 0, cx, cy), image);
    CGContextRelease(context);
    return picture;
}

// the displays, or none when the user has not allowed the capture
NSArray<SCDisplay*>* Displays()
{
    __block NSArray<SCDisplay*>* displays = nil;
    dispatch_semaphore_t done = dispatch_semaphore_create(0);
    [SCShareableContent getShareableContentExcludingDesktopWindows:NO
                                               onScreenWindowsOnly:YES
                                                 completionHandler:^(SCShareableContent* content, NSError*) {
                                                   displays = content.displays;
                                                   dispatch_semaphore_signal(done);
                                                 }];
    if (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC)) != 0)
        return nil;
    return displays;
}

bool Capture(QWidget*, DesktopArea area, bool cursor, QImage& picture)
{
    if (!CGPreflightScreenCaptureAccess())
    {
        CGRequestScreenCaptureAccess(); // the system's question; its answer counts from the program's next start
        return false;
    }
    @autoreleasepool
    {
        NSArray<SCDisplay*>* displays = Displays();
        if (displays.count == 0)
            return false;
        CGRect all = CGRectNull;
        for (SCDisplay* display in displays)
            all = CGRectUnion(all, display.frame);
        CGRect wanted = all;
        if (area == DesktopArea::Screen)
            wanted = CGDisplayBounds(CGMainDisplayID());
        else if (area != DesktopArea::AllScreens)
            if (const FrontWindow front = ForegroundWindow(area == DesktopArea::Application); front.found)
            {
                wanted = front.bounds;
                if (area == DesktopArea::Client)
                {
                    // another program's title bar is not told: the system's standard one
                    const NSRect frame = NSMakeRect(0, 0, 400, 400);
                    const CGFloat title = frame.size.height - [NSWindow contentRectForFrameRect:frame styleMask:NSWindowStyleMaskTitled].size.height;
                    if (wanted.size.height > title)
                        wanted.origin.y += title, wanted.size.height -= title;
                }
            }
        wanted = CGRectIntersection(wanted, all);
        if (CGRectIsEmpty(wanted))
            return false;
        // each display's part in the sharpest one's pixels
        struct Part
        {
            SCContentFilter* filter;
            CGRect inside, source;
        };
        std::vector<Part> parts;
        double scale = 1;
        for (SCDisplay* display in displays)
        {
            const CGRect inside = CGRectIntersection(wanted, display.frame);
            if (CGRectIsEmpty(inside))
                continue;
            SCContentFilter* filter = [[SCContentFilter alloc] initWithDisplay:display excludingWindows:@[]];
            scale = std::max(scale, static_cast<double>(filter.pointPixelScale));
            parts.push_back({filter, inside, CGRectOffset(inside, -display.frame.origin.x, -display.frame.origin.y)});
        }
        QImage whole(static_cast<int>(std::lround(wanted.size.width * scale)), static_cast<int>(std::lround(wanted.size.height * scale)),
                     QImage::Format_ARGB32_Premultiplied);
        if (whole.isNull() || parts.empty())
            return false;
        whole.fill(Qt::black);
        for (const Part& part : parts)
        {
            SCStreamConfiguration* settings = [[SCStreamConfiguration alloc] init];
            settings.sourceRect = part.source;
            settings.width = static_cast<size_t>(std::lround(part.source.size.width * scale));
            settings.height = static_cast<size_t>(std::lround(part.source.size.height * scale));
            settings.showsCursor = cursor;
            settings.captureResolution = SCCaptureResolutionBest;
            __block CGImageRef taken = nullptr;
            dispatch_semaphore_t done = dispatch_semaphore_create(0);
            [SCScreenshotManager captureImageWithFilter:part.filter
                                          configuration:settings
                                      completionHandler:^(CGImageRef image, NSError*) {
                                        taken = image != nullptr ? CGImageRetain(image) : nullptr;
                                        dispatch_semaphore_signal(done);
                                      }];
            if (dispatch_semaphore_wait(done, dispatch_time(DISPATCH_TIME_NOW, 10 * NSEC_PER_SEC)) != 0 || taken == nullptr)
                return false;
            const QImage shown = PictureOf(taken);
            CGImageRelease(taken);
            QPainter(&whole).drawImage(QPoint(static_cast<int>(std::lround((part.inside.origin.x - wanted.origin.x) * scale)),
                                              static_cast<int>(std::lround((part.inside.origin.y - wanted.origin.y) * scale))),
                                       shown);
        }
        picture = whole.convertToFormat(QImage::Format_ARGB32);
        return !picture.isNull();
    }
}

// --- the keys of the whole desktop
struct HotKey
{
    EventHotKeyRef key = nullptr;
    std::function<void()> pressed;
};
std::map<int, HotKey>& HotKeys()
{
    static std::map<int, HotKey> keys;
    return keys;
}
constexpr OSType HotKeySignature = 'Slly';

OSStatus HotKeyPressed(EventHandlerCallRef, EventRef event, void*)
{
    EventHotKeyID id{};
    if (GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr, sizeof(id), nullptr, &id) != noErr ||
        id.signature != HotKeySignature)
        return eventNotHandledErr;
    const auto found = HotKeys().find(static_cast<int>(id.id));
    if (found == HotKeys().end())
        return eventNotHandledErr;
    const std::function<void()> pressed = found->second.pressed; // it may release the key
    pressed();
    return noErr;
}

// a Windows virtual key as the Mac's keyboard position of it (the ANSI layout's)
int MacKey(std::uint32_t key)
{
    static const std::map<std::uint32_t, int> keys = {
        {'A', kVK_ANSI_A}, {'B', kVK_ANSI_B}, {'C', kVK_ANSI_C}, {'D', kVK_ANSI_D}, {'E', kVK_ANSI_E}, {'F', kVK_ANSI_F},
        {'G', kVK_ANSI_G}, {'H', kVK_ANSI_H}, {'I', kVK_ANSI_I}, {'J', kVK_ANSI_J}, {'K', kVK_ANSI_K}, {'L', kVK_ANSI_L},
        {'M', kVK_ANSI_M}, {'N', kVK_ANSI_N}, {'O', kVK_ANSI_O}, {'P', kVK_ANSI_P}, {'Q', kVK_ANSI_Q}, {'R', kVK_ANSI_R},
        {'S', kVK_ANSI_S}, {'T', kVK_ANSI_T}, {'U', kVK_ANSI_U}, {'V', kVK_ANSI_V}, {'W', kVK_ANSI_W}, {'X', kVK_ANSI_X},
        {'Y', kVK_ANSI_Y}, {'Z', kVK_ANSI_Z}, {'0', kVK_ANSI_0}, {'1', kVK_ANSI_1}, {'2', kVK_ANSI_2}, {'3', kVK_ANSI_3},
        {'4', kVK_ANSI_4}, {'5', kVK_ANSI_5}, {'6', kVK_ANSI_6}, {'7', kVK_ANSI_7}, {'8', kVK_ANSI_8}, {'9', kVK_ANSI_9},
        // F1 to F20
        {0x70, kVK_F1}, {0x71, kVK_F2}, {0x72, kVK_F3}, {0x73, kVK_F4}, {0x74, kVK_F5}, {0x75, kVK_F6}, {0x76, kVK_F7},
        {0x77, kVK_F8}, {0x78, kVK_F9}, {0x79, kVK_F10}, {0x7A, kVK_F11}, {0x7B, kVK_F12}, {0x7C, kVK_F13}, {0x7D, kVK_F14},
        {0x7E, kVK_F15}, {0x7F, kVK_F16}, {0x80, kVK_F17}, {0x81, kVK_F18}, {0x82, kVK_F19}, {0x83, kVK_F20},
        // Page Up, Page Down, End, Home, the arrows, Insert (the Mac's Help), Delete
        {0x21, kVK_PageUp}, {0x22, kVK_PageDown}, {0x23, kVK_End}, {0x24, kVK_Home}, {0x25, kVK_LeftArrow}, {0x26, kVK_UpArrow},
        {0x27, kVK_RightArrow}, {0x28, kVK_DownArrow}, {0x2D, kVK_Help}, {0x2E, kVK_ForwardDelete},
        // the keypad: 0 to 9, * + - . /
        {0x60, kVK_ANSI_Keypad0}, {0x61, kVK_ANSI_Keypad1}, {0x62, kVK_ANSI_Keypad2}, {0x63, kVK_ANSI_Keypad3}, {0x64, kVK_ANSI_Keypad4},
        {0x65, kVK_ANSI_Keypad5}, {0x66, kVK_ANSI_Keypad6}, {0x67, kVK_ANSI_Keypad7}, {0x68, kVK_ANSI_Keypad8}, {0x69, kVK_ANSI_Keypad9},
        {0x6A, kVK_ANSI_KeypadMultiply}, {0x6B, kVK_ANSI_KeypadPlus}, {0x6D, kVK_ANSI_KeypadMinus}, {0x6E, kVK_ANSI_KeypadDecimal},
        {0x6F, kVK_ANSI_KeypadDivide},
        // the punctuation of the US layout
        {0xBA, kVK_ANSI_Semicolon}, {0xBB, kVK_ANSI_Equal}, {0xBC, kVK_ANSI_Comma}, {0xBD, kVK_ANSI_Minus}, {0xBE, kVK_ANSI_Period},
        {0xBF, kVK_ANSI_Slash}, {0xC0, kVK_ANSI_Grave}, {0xDB, kVK_ANSI_LeftBracket}, {0xDC, kVK_ANSI_Backslash},
        {0xDD, kVK_ANSI_RightBracket}, {0xDE, kVK_ANSI_Quote}};
    const auto found = keys.find(key);
    return found != keys.end() ? found->second : -1;
}

// a key macOS itself answers (the Mac's Keyboard settings): Carbon would register it and never report it
bool SystemKey(int key, UInt32 modifiers)
{
    CFArrayRef listed = nullptr;
    if (CopySymbolicHotKeys(&listed) != noErr || listed == nullptr)
        return false;
    NSArray* keys = CFBridgingRelease(listed);
    for (NSDictionary* one in keys)
        if ([one[(__bridge NSString*)kHISymbolicHotKeyEnabled] boolValue] && [one[(__bridge NSString*)kHISymbolicHotKeyCode] intValue] == key &&
            ([one[(__bridge NSString*)kHISymbolicHotKeyModifiers] unsignedIntValue] & (cmdKey | shiftKey | optionKey | controlKey)) == modifiers)
            return true;
    return false;
}

void ReleaseKey(int id)
{
    const auto found = HotKeys().find(id);
    if (found == HotKeys().end())
        return;
    UnregisterEventHotKey(found->second.key);
    HotKeys().erase(found);
}

bool TakeKey(int id, std::uint32_t modifiers, std::uint32_t key, std::function<void()> pressed)
{
    static const bool installed = [] {
        const EventTypeSpec type = {kEventClassKeyboard, kEventHotKeyPressed};
        return InstallEventHandler(GetApplicationEventTarget(), &HotKeyPressed, 1, &type, nullptr, nullptr) == noErr;
    }();
    const int code = MacKey(key);
    if (!installed || code < 0)
        return false;
    // MOD_ALT 1, MOD_CONTROL 2, MOD_SHIFT 4
    const UInt32 held = ((modifiers & 1) != 0 ? optionKey : 0) | ((modifiers & 2) != 0 ? controlKey : 0) | ((modifiers & 4) != 0 ? shiftKey : 0);
    if (SystemKey(code, held))
        return false;
    ReleaseKey(id);
    HotKey taken;
    taken.pressed = std::move(pressed);
    const EventHotKeyID name = {HotKeySignature, static_cast<UInt32>(id)};
    if (RegisterEventHotKey(static_cast<UInt32>(code), held, name, GetApplicationEventTarget(), kEventHotKeyExclusive, &taken.key) != noErr)
        return false;
    HotKeys()[id] = std::move(taken);
    return true;
}

// --- the wallpaper: each screen's picture and its options, as JSON
QByteArray Wallpaper()
{
    QJsonArray screens;
    for (NSScreen* screen in NSScreen.screens)
    {
        QJsonObject one;
        one[QStringLiteral("file")] = QString::fromNSString([NSWorkspace.sharedWorkspace desktopImageURLForScreen:screen].path);
        NSDictionary<NSWorkspaceDesktopImageOptionKey, id>* options = [NSWorkspace.sharedWorkspace desktopImageOptionsForScreen:screen];
        if (NSNumber* scaling = options[NSWorkspaceDesktopImageScalingKey])
            one[QStringLiteral("scaling")] = scaling.intValue;
        if (NSNumber* clipping = options[NSWorkspaceDesktopImageAllowClippingKey])
            one[QStringLiteral("clipping")] = static_cast<bool>(clipping.boolValue);
        if (NSColor* color = [options[NSWorkspaceDesktopImageFillColorKey] colorUsingColorSpace:NSColorSpace.sRGBColorSpace])
            one[QStringLiteral("color")] = QJsonArray{color.redComponent, color.greenComponent, color.blueComponent};
        screens.append(one);
    }
    return QJsonDocument(screens).toJson(QJsonDocument::Compact);
}

bool SetScreen(NSScreen* screen, const QString& file, NSDictionary<NSWorkspaceDesktopImageOptionKey, id>* options)
{
    return !file.isEmpty() && QFile::exists(file) &&
           [NSWorkspace.sharedWorkspace setDesktopImageURL:[NSURL fileURLWithPath:file.toNSString()] forScreen:screen options:options error:nil];
}

bool RestoreWallpaper(const QByteArray& state)
{
    const QJsonArray screens = QJsonDocument::fromJson(state).array();
    bool all = !screens.isEmpty();
    qsizetype index = 0;
    for (NSScreen* screen in NSScreen.screens)
    {
        if (screens.isEmpty())
            break;
        const QJsonObject one = screens[std::min(index++, screens.size() - 1)].toObject(); // a screen added since: the last one's
        NSMutableDictionary<NSWorkspaceDesktopImageOptionKey, id>* options = [NSMutableDictionary dictionary];
        if (one.contains(QStringLiteral("scaling")))
            options[NSWorkspaceDesktopImageScalingKey] = @(one[QStringLiteral("scaling")].toInt());
        if (one.contains(QStringLiteral("clipping")))
            options[NSWorkspaceDesktopImageAllowClippingKey] = @(one[QStringLiteral("clipping")].toBool());
        if (const QJsonArray color = one[QStringLiteral("color")].toArray(); color.size() == 3)
            options[NSWorkspaceDesktopImageFillColorKey] = [NSColor colorWithSRGBRed:color[0].toDouble()
                                                                               green:color[1].toDouble()
                                                                                blue:color[2].toDouble()
                                                                               alpha:1];
        all = SetScreen(screen, one[QStringLiteral("file")].toString(), options) && all;
    }
    return all;
}

bool SetEverywhere(const QString& file, NSImageScaling scaling)
{
    bool all = NSScreen.screens.count > 0;
    for (NSScreen* screen in NSScreen.screens)
        all = SetScreen(screen, file,
                        @{NSWorkspaceDesktopImageScalingKey : @(scaling), NSWorkspaceDesktopImageAllowClippingKey : @NO,
                          NSWorkspaceDesktopImageFillColorKey : NSColor.blackColor}) &&
              all;
    return all;
}

bool ClearWallpaper()
{
    // macOS has no desktop without a picture: one of a single colour
    QImage plain(64, 64, QImage::Format_RGB32);
    plain.fill(Qt::black);
    const QString file = Desktop().pictureFolder() + QStringLiteral("/PictView_NoWallpaper.png");
    return plain.save(file) && SetEverywhere(file, NSImageScaleAxesIndependently);
}

// --- the printer
bool ChoosePrinter(QWidget*, QPrinter& printer)
{
    @autoreleasepool
    {
        NSPrintInfo* info = [[NSPrintInfo sharedPrintInfo] copy];
        if (NSPrinter* chosen = [NSPrinter printerWithName:printer.printerName().toNSString()])
            info.printer = chosen;
        const QPageLayout before = printer.pageLayout();
        const QSizeF size = before.pageSize().size(QPageSize::Point);
        const bool wide = before.orientation() == QPageLayout::Landscape;
        info.paperSize = wide ? NSMakeSize(size.height(), size.width()) : NSMakeSize(size.width(), size.height());
        info.orientation = wide ? NSPaperOrientationLandscape : NSPaperOrientationPortrait;
        info.dictionary[NSPrintCopies] = @(printer.copyCount());
        NSPrintPanel* panel = [NSPrintPanel printPanel];
        panel.options = NSPrintPanelShowsCopies | NSPrintPanelShowsPaperSize | NSPrintPanelShowsOrientation;
        [panel setDefaultButtonTitle:[[NSBundle bundleForClass:NSApplication.class] localizedStringForKey:@"OK" value:@"OK" table:@"Common"]];
        if ([panel runModalWithPrintInfo:info] != NSModalResponseOK)
            return false;
        if ([info.jobDisposition isEqualToString:NSPrintSaveJob])
        {
            // the panel's own Save as PDF
            NSURL* file = info.dictionary[NSPrintJobSavingURL];
            if (file == nil)
                return false;
            printer.setOutputFormat(QPrinter::PdfFormat);
            printer.setOutputFileName(QString::fromNSString(file.path));
        }
        else if ([info.jobDisposition isEqualToString:NSPrintPreviewJob])
        {
            // the panel's own Open in Preview
            printer.setOutputFormat(QPrinter::PdfFormat);
            printer.setOutputFileName(PrintPreviewFile());
        }
        else
        {
            printer.setOutputFileName(QString());
            printer.setOutputFormat(QPrinter::NativeFormat);
            printer.setPrinterName(QString::fromNSString(info.printer.name));
        }
        const bool landscape = info.orientation == NSPaperOrientationLandscape;
        const NSSize paper = info.paperSize;
        const QSizeF upright = landscape ? QSizeF(paper.height, paper.width) : QSizeF(paper.width, paper.height);
        printer.setPageSize(QPageSize(upright, QPageSize::Point, QString(), QPageSize::FuzzyMatch));
        printer.setPageOrientation(landscape ? QPageLayout::Landscape : QPageLayout::Portrait);
        printer.setCopyCount(std::max(1, [info.dictionary[NSPrintCopies] intValue]));
        return true;
    }
}
} // namespace

void FillDesktop(PluginDesktop& desktop)
{
    desktop.capture = &Capture;
    desktop.takeKey = &TakeKey;
    desktop.releaseKey = &ReleaseKey;
    desktop.wallpaper = &Wallpaper;
    desktop.restoreWallpaper = &RestoreWallpaper;
    desktop.setWallpaper = [](const QString& file, WallpaperStyle style) {
        return SetEverywhere(file, style == WallpaperStyle::Stretch ? NSImageScaleAxesIndependently : NSImageScaleNone);
    };
    desktop.clearWallpaper = &ClearWallpaper;
    desktop.hasStyle = [](WallpaperStyle style) { return style != WallpaperStyle::Tile; };
    desktop.choosePrinter = &ChoosePrinter;
}
} // namespace sally::qt
