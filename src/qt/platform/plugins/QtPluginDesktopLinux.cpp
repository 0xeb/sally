// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtPluginDesktop.h"

#include "QtDesktopPortal.h"
#include "../QtPlatformServices.h"

#include <QCoreApplication>
#include <QDBusUnixFileDescriptor>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QPainter>
#include <QPrintDialog>
#include <QPrinter>
#include <QPrinterInfo>
#include <QProcess>
#include <QScreen>
#include <QSocketNotifier>
#include <QUrl>
#include <QWidget>

#include <dlfcn.h>
#include <xcb/shape.h>
#include <xcb/xcb.h>
#include <xcb/xfixes.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace sally::qt
{
namespace
{
bool Wayland()
{
    return qgetenv("XDG_SESSION_TYPE") == "wayland" || !qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY");
}

template <class T> struct Freed
{
    T* value;
    explicit Freed(T* v) : value(v) {}
    ~Freed() { std::free(value); }
    Freed(const Freed&) = delete;
    Freed& operator=(const Freed&) = delete;
    T* operator->() const { return value; }
    explicit operator bool() const { return value != nullptr; }
};

#define SALLY_XCB(name) decltype(&::name) name = nullptr
struct X11
{
    SALLY_XCB(xcb_connect);
    SALLY_XCB(xcb_disconnect);
    SALLY_XCB(xcb_connection_has_error);
    SALLY_XCB(xcb_get_setup);
    SALLY_XCB(xcb_setup_roots_iterator);
    SALLY_XCB(xcb_screen_next);
    SALLY_XCB(xcb_get_file_descriptor);
    SALLY_XCB(xcb_poll_for_event);
    SALLY_XCB(xcb_flush);
    SALLY_XCB(xcb_request_check);
    SALLY_XCB(xcb_intern_atom);
    SALLY_XCB(xcb_intern_atom_reply);
    SALLY_XCB(xcb_get_property);
    SALLY_XCB(xcb_get_property_reply);
    SALLY_XCB(xcb_get_property_value);
    SALLY_XCB(xcb_get_property_value_length);
    SALLY_XCB(xcb_get_geometry);
    SALLY_XCB(xcb_get_geometry_reply);
    SALLY_XCB(xcb_translate_coordinates);
    SALLY_XCB(xcb_translate_coordinates_reply);
    SALLY_XCB(xcb_query_tree);
    SALLY_XCB(xcb_query_tree_reply);
    SALLY_XCB(xcb_get_window_attributes);
    SALLY_XCB(xcb_get_window_attributes_reply);
    SALLY_XCB(xcb_get_image);
    SALLY_XCB(xcb_get_image_reply);
    SALLY_XCB(xcb_get_image_data);
    SALLY_XCB(xcb_get_keyboard_mapping);
    SALLY_XCB(xcb_get_keyboard_mapping_reply);
    SALLY_XCB(xcb_get_keyboard_mapping_keysyms);
    SALLY_XCB(xcb_get_keyboard_mapping_keysyms_length);
    SALLY_XCB(xcb_grab_key_checked);
    SALLY_XCB(xcb_ungrab_key);
    SALLY_XCB(xcb_xfixes_query_version);
    SALLY_XCB(xcb_xfixes_query_version_reply);
    SALLY_XCB(xcb_xfixes_get_cursor_image);
    SALLY_XCB(xcb_xfixes_get_cursor_image_reply);
    SALLY_XCB(xcb_xfixes_get_cursor_image_cursor_image);
    SALLY_XCB(xcb_shape_get_rectangles);
    SALLY_XCB(xcb_shape_get_rectangles_reply);
    SALLY_XCB(xcb_shape_get_rectangles_rectangles);
    SALLY_XCB(xcb_shape_get_rectangles_rectangles_length);

    xcb_connection_t* connection = nullptr;
    xcb_screen_t* screen = nullptr;

    template <class F> static bool Load(void* library, const char* name, F& function)
    {
        function = library != nullptr ? reinterpret_cast<F>(dlsym(library, name)) : nullptr;
        return function != nullptr;
    }
    bool Open()
    {
        void* xcb = dlopen("libxcb.so.1", RTLD_NOW);
        void* fixes = dlopen("libxcb-xfixes.so.0", RTLD_NOW);
        void* shape = dlopen("libxcb-shape.so.0", RTLD_NOW);
#define SALLY_LOAD(library, name) Load(library, #name, name)
        if (!SALLY_LOAD(xcb, xcb_connect) || !SALLY_LOAD(xcb, xcb_disconnect) || !SALLY_LOAD(xcb, xcb_connection_has_error) ||
            !SALLY_LOAD(xcb, xcb_get_setup) || !SALLY_LOAD(xcb, xcb_setup_roots_iterator) || !SALLY_LOAD(xcb, xcb_screen_next) ||
            !SALLY_LOAD(xcb, xcb_get_file_descriptor) || !SALLY_LOAD(xcb, xcb_poll_for_event) || !SALLY_LOAD(xcb, xcb_flush) ||
            !SALLY_LOAD(xcb, xcb_request_check) || !SALLY_LOAD(xcb, xcb_intern_atom) || !SALLY_LOAD(xcb, xcb_intern_atom_reply) ||
            !SALLY_LOAD(xcb, xcb_get_property) || !SALLY_LOAD(xcb, xcb_get_property_reply) || !SALLY_LOAD(xcb, xcb_get_property_value) ||
            !SALLY_LOAD(xcb, xcb_get_property_value_length) || !SALLY_LOAD(xcb, xcb_get_geometry) ||
            !SALLY_LOAD(xcb, xcb_get_geometry_reply) || !SALLY_LOAD(xcb, xcb_translate_coordinates) ||
            !SALLY_LOAD(xcb, xcb_translate_coordinates_reply) || !SALLY_LOAD(xcb, xcb_query_tree) || !SALLY_LOAD(xcb, xcb_query_tree_reply) ||
            !SALLY_LOAD(xcb, xcb_get_window_attributes) || !SALLY_LOAD(xcb, xcb_get_window_attributes_reply) ||
            !SALLY_LOAD(xcb, xcb_get_image) || !SALLY_LOAD(xcb, xcb_get_image_reply) || !SALLY_LOAD(xcb, xcb_get_image_data) ||
            !SALLY_LOAD(xcb, xcb_get_keyboard_mapping) || !SALLY_LOAD(xcb, xcb_get_keyboard_mapping_reply) ||
            !SALLY_LOAD(xcb, xcb_get_keyboard_mapping_keysyms) || !SALLY_LOAD(xcb, xcb_get_keyboard_mapping_keysyms_length) ||
            !SALLY_LOAD(xcb, xcb_grab_key_checked) || !SALLY_LOAD(xcb, xcb_ungrab_key))
            return false;
        SALLY_LOAD(fixes, xcb_xfixes_query_version) && SALLY_LOAD(fixes, xcb_xfixes_query_version_reply) &&
            SALLY_LOAD(fixes, xcb_xfixes_get_cursor_image) && SALLY_LOAD(fixes, xcb_xfixes_get_cursor_image_reply) &&
            SALLY_LOAD(fixes, xcb_xfixes_get_cursor_image_cursor_image);
        SALLY_LOAD(shape, xcb_shape_get_rectangles) && SALLY_LOAD(shape, xcb_shape_get_rectangles_reply) &&
            SALLY_LOAD(shape, xcb_shape_get_rectangles_rectangles) && SALLY_LOAD(shape, xcb_shape_get_rectangles_rectangles_length);
#undef SALLY_LOAD
        int number = 0;
        connection = xcb_connect(nullptr, &number);
        if (connection == nullptr || xcb_connection_has_error(connection) != 0)
            return false;
        auto roots = xcb_setup_roots_iterator(xcb_get_setup(connection));
        for (; roots.rem > 1 && number > 0; --number)
            xcb_screen_next(&roots);
        screen = roots.data;
        return screen != nullptr;
    }
    static X11* Get()
    {
        static X11 x11;
        static const bool open = x11.Open();
        return open && x11.xcb_connection_has_error(x11.connection) == 0 ? &x11 : nullptr;
    }

    std::vector<std::uint32_t> Property(xcb_window_t window, const char* name)
    {
        const Freed atom(xcb_intern_atom_reply(connection, xcb_intern_atom(connection, 1, static_cast<uint16_t>(strlen(name)), name), nullptr));
        if (!atom || atom->atom == XCB_ATOM_NONE)
            return {};
        const Freed reply(xcb_get_property_reply(connection, xcb_get_property(connection, 0, window, atom->atom, XCB_ATOM_ANY, 0, 64), nullptr));
        if (!reply || reply->format != 32)
            return {};
        const auto* values = static_cast<const std::uint32_t*>(xcb_get_property_value(reply.value));
        std::vector<std::uint32_t> all(static_cast<std::size_t>(std::max(xcb_get_property_value_length(reply.value), 0)) / 4);
        std::copy_n(values, all.size(), all.begin());
        return all;
    }
    bool Shown(xcb_window_t window)
    {
        const Freed reply(xcb_get_window_attributes_reply(connection, xcb_get_window_attributes(connection, window), nullptr));
        return reply && reply->map_state == XCB_MAP_STATE_VIEWABLE;
    }
    xcb_window_t ParentOf(xcb_window_t window)
    {
        const Freed reply(xcb_query_tree_reply(connection, xcb_query_tree(connection, window), nullptr));
        return reply ? reply->parent : XCB_WINDOW_NONE;
    }
    QRect RectOf(xcb_window_t window)
    {
        const Freed size(xcb_get_geometry_reply(connection, xcb_get_geometry(connection, window), nullptr));
        const Freed at(xcb_translate_coordinates_reply(connection, xcb_translate_coordinates(connection, window, screen->root, 0, 0), nullptr));
        if (!size || !at)
            return QRect();
        const int border = size->border_width;
        return QRect(at->dst_x - border, at->dst_y - border, size->width + 2 * border, size->height + 2 * border);
    }
    xcb_window_t FrameOf(xcb_window_t window)
    {
        for (xcb_window_t parent = ParentOf(window); parent != XCB_WINDOW_NONE && parent != screen->root; parent = ParentOf(parent))
            window = parent;
        return window;
    }
    xcb_window_t Foreground()
    {
        const std::vector<std::uint32_t> active = Property(screen->root, "_NET_ACTIVE_WINDOW");
        return !active.empty() && active[0] != XCB_WINDOW_NONE && Shown(active[0]) ? active[0] : XCB_WINDOW_NONE;
    }
};

QRect PrimaryScreen(const X11& x)
{
    const QRect whole(0, 0, x.screen->width_in_pixels, x.screen->height_in_pixels);
    const QScreen* primary = QGuiApplication::primaryScreen();
    if (primary == nullptr)
        return whole;
    const QRect r(primary->geometry().topLeft(), (QSizeF(primary->geometry().size()) * primary->devicePixelRatio()).toSize());
    return r.intersected(whole).isEmpty() ? whole : r;
}

void DrawPointer(X11& x, QImage& picture, const QPoint& origin)
{
    if (x.xcb_xfixes_get_cursor_image_cursor_image == nullptr)
        return;
    const Freed version(x.xcb_xfixes_query_version_reply(x.connection, x.xcb_xfixes_query_version(x.connection, 4, 0), nullptr));
    const Freed pointer(version ? x.xcb_xfixes_get_cursor_image_reply(x.connection, x.xcb_xfixes_get_cursor_image(x.connection), nullptr) : nullptr);
    if (!pointer)
        return;
    const QImage image(reinterpret_cast<const uchar*>(x.xcb_xfixes_get_cursor_image_cursor_image(pointer.value)), pointer->width, pointer->height,
                       pointer->width * 4, QImage::Format_ARGB32_Premultiplied);
    QPainter(&picture).drawImage(QPoint(pointer->x - pointer->xhot, pointer->y - pointer->yhot) - origin, image);
}

bool CaptureX11(DesktopArea area, bool cursor, QImage& picture)
{
    X11* x = X11::Get();
    if (x == nullptr)
        return false;
    const QRect all(0, 0, x->screen->width_in_pixels, x->screen->height_in_pixels);
    QRect wanted = area == DesktopArea::Screen ? PrimaryScreen(*x) : all;
    xcb_window_t shaped = XCB_WINDOW_NONE;
    if (area != DesktopArea::Screen && area != DesktopArea::AllScreens)
        if (xcb_window_t window = x->Foreground(); window != XCB_WINDOW_NONE)
        {
            if (area == DesktopArea::Application)
                for (int depth = 0; depth < 16; ++depth)
                {
                    const std::vector<std::uint32_t> owner = x->Property(window, "WM_TRANSIENT_FOR");
                    if (owner.empty() || owner[0] == XCB_WINDOW_NONE || owner[0] == x->screen->root || owner[0] == window || !x->Shown(owner[0]))
                        break;
                    window = owner[0];
                }
            const std::vector<std::uint32_t> shadow = x->Property(window, "_GTK_FRAME_EXTENTS");
            shaped = area == DesktopArea::Client ? XCB_WINDOW_NONE : x->FrameOf(window);
            wanted = x->RectOf(shaped != XCB_WINDOW_NONE ? shaped : window);
            if (shadow.size() == 4)
            {
                wanted = x->RectOf(window).adjusted(static_cast<int>(shadow[0]), static_cast<int>(shadow[2]), -static_cast<int>(shadow[1]),
                                                    -static_cast<int>(shadow[3]));
                shaped = XCB_WINDOW_NONE;
            }
        }
    QRect inside = wanted.intersected(all);
    if (inside.isEmpty())
        inside = all, shaped = XCB_WINDOW_NONE;
    const Freed image(x->xcb_get_image_reply(
        x->connection,
        x->xcb_get_image(x->connection, XCB_IMAGE_FORMAT_Z_PIXMAP, x->screen->root, static_cast<int16_t>(inside.x()), static_cast<int16_t>(inside.y()),
                         static_cast<uint16_t>(inside.width()), static_cast<uint16_t>(inside.height()), ~0u),
        nullptr));
    if (!image || (image->depth != 24 && image->depth != 32))
        return false;
    picture = QImage(x->xcb_get_image_data(image.value), inside.width(), inside.height(), inside.width() * 4, QImage::Format_RGB32)
                  .convertToFormat(QImage::Format_ARGB32);
    if (picture.isNull())
        return false;
    picture.detach();
    if (cursor)
        DrawPointer(*x, picture, inside.topLeft());
    if (shaped != XCB_WINDOW_NONE && x->xcb_shape_get_rectangles_rectangles_length != nullptr)
    {
        const Freed shape(x->xcb_shape_get_rectangles_reply(x->connection, x->xcb_shape_get_rectangles(x->connection, shaped, XCB_SHAPE_SK_BOUNDING), nullptr));
        const int count = shape ? x->xcb_shape_get_rectangles_rectangles_length(shape.value) : 0;
        if (count > 1)
        {
            QImage part(picture.size(), QImage::Format_ARGB32);
            part.fill(Qt::transparent);
            QPainter painter(&part);
            const xcb_rectangle_t* r = x->xcb_shape_get_rectangles_rectangles(shape.value);
            for (int i = 0; i < count; ++i)
            {
                const QRect one = QRect(r[i].x, r[i].y, r[i].width, r[i].height).translated(wanted.topLeft() - inside.topLeft());
                painter.drawImage(one.topLeft(), picture, one);
            }
            painter.end();
            picture = part;
        }
    }
    return true;
}

bool CapturePortal(DesktopArea area, bool, QImage& picture)
{
    const bool chosen = area != DesktopArea::Screen && area != DesktopArea::AllScreens;
    QVariantMap results;
    if (!QtPortalRequest().Run(QStringLiteral("org.freedesktop.portal.Screenshot"), QStringLiteral("Screenshot"), {QString()},
                               {{QStringLiteral("interactive"), chosen}, {QStringLiteral("modal"), true}}, results))
        return false;
    const QString file = QUrl(results.value(QStringLiteral("uri")).toString()).toLocalFile();
    if (file.isEmpty() || !picture.load(file))
        return false;
    QFile::remove(file);
    if (area == DesktopArea::Screen)
        if (const QScreen* primary = QGuiApplication::primaryScreen(); primary != nullptr && QGuiApplication::screens().size() > 1)
        {
            const bool places = QGuiApplication::platformName() == QLatin1String("xcb");
            const auto shown = [places](const QScreen& screen) {
                const QRect r = screen.geometry();
                return places ? QRect(r.topLeft(), (QSizeF(r.size()) * screen.devicePixelRatio()).toSize()) : r;
            };
            QRect whole;
            for (const QScreen* screen : QGuiApplication::screens())
                whole |= shown(*screen);
            const QRect part = shown(*primary);
            const double sx = static_cast<double>(picture.width()) / whole.width(), sy = static_cast<double>(picture.height()) / whole.height();
            picture = picture.copy(QRectF((part.x() - whole.x()) * sx, (part.y() - whole.y()) * sy, part.width() * sx, part.height() * sy).toRect());
        }
    picture = picture.convertToFormat(QImage::Format_ARGB32);
    return !picture.isNull();
}

std::uint32_t KeySymbol(std::uint32_t key)
{
    if (key >= 'A' && key <= 'Z')
        return key + 0x20;
    if (key >= '0' && key <= '9')
        return key;
    if (key >= 0x70 && key <= 0x87)
        return 0xFFBE + key - 0x70;
    if (key >= 0x60 && key <= 0x69)
        return 0xFFB0 + key - 0x60;
    static const std::map<std::uint32_t, std::uint32_t> symbols = {
        {0x13, 0xFF13}, {0x21, 0xFF55}, {0x22, 0xFF56}, {0x23, 0xFF57}, {0x24, 0xFF50}, {0x25, 0xFF51}, {0x26, 0xFF52}, {0x27, 0xFF53},
        {0x28, 0xFF54}, {0x2C, 0xFF61}, {0x2D, 0xFF63}, {0x2E, 0xFFFF}, {0x6A, 0xFFAA}, {0x6B, 0xFFAB}, {0x6D, 0xFFAD}, {0x6E, 0xFFAE},
        {0x6F, 0xFFAF}, {0xBA, ';'}, {0xBB, '='}, {0xBC, ','}, {0xBD, '-'}, {0xBE, '.'}, {0xBF, '/'}, {0xC0, '`'}, {0xDB, '['},
        {0xDC, '\\'}, {0xDD, ']'}, {0xDE, '\''}};
    const auto found = symbols.find(key);
    return found != symbols.end() ? found->second : 0;
}

struct Grab
{
    xcb_keycode_t code = 0;
    std::uint16_t held = 0;
    std::function<void()> pressed;
};
std::map<int, Grab>& Grabs()
{
    static std::map<int, Grab> grabs;
    return grabs;
}
constexpr std::uint16_t Locks[] = {0, XCB_MOD_MASK_LOCK, XCB_MOD_MASK_2, XCB_MOD_MASK_LOCK | XCB_MOD_MASK_2};

void ReadKeys(X11& x)
{
    while (const Freed event{x.xcb_poll_for_event(x.connection)})
    {
        if ((event->response_type & 0x7F) != XCB_KEY_PRESS)
            continue;
        const auto* key = reinterpret_cast<const xcb_key_press_event_t*>(event.value);
        const std::uint16_t held = key->state & (XCB_MOD_MASK_SHIFT | XCB_MOD_MASK_CONTROL | XCB_MOD_MASK_1);
        std::vector<std::function<void()>> run;
        for (const auto& [id, grab] : Grabs())
            if (grab.code == key->detail && grab.held == held)
                run.push_back(grab.pressed);
        for (const auto& pressed : run)
            pressed();
    }
}

void ReleaseX11(int id)
{
    X11* x = X11::Get();
    const auto found = Grabs().find(id);
    if (x == nullptr || found == Grabs().end())
        return;
    for (const std::uint16_t lock : Locks)
        x->xcb_ungrab_key(x->connection, found->second.code, x->screen->root, found->second.held | lock);
    x->xcb_flush(x->connection);
    Grabs().erase(found);
}

bool TakeX11(int id, std::uint32_t modifiers, std::uint32_t key, std::function<void()> pressed)
{
    X11* x = X11::Get();
    const std::uint32_t symbol = KeySymbol(key);
    if (x == nullptr || symbol == 0)
        return false;
    const xcb_setup_t* setup = x->xcb_get_setup(x->connection);
    const int first = setup->min_keycode, count = setup->max_keycode - first + 1;
    const Freed map(x->xcb_get_keyboard_mapping_reply(
        x->connection, x->xcb_get_keyboard_mapping(x->connection, static_cast<xcb_keycode_t>(first), static_cast<uint8_t>(count)), nullptr));
    if (!map)
        return false;
    Grab grab;
    const xcb_keysym_t* symbols = x->xcb_get_keyboard_mapping_keysyms(map.value);
    const int each = map->keysyms_per_keycode, length = x->xcb_get_keyboard_mapping_keysyms_length(map.value);
    for (int level = 0; level < each && grab.code == 0; ++level)
        for (int i = level; i < length; i += each)
            if (symbols[i] == symbol)
            {
                grab.code = static_cast<xcb_keycode_t>(first + i / each);
                break;
            }
    if (grab.code == 0)
        return false;
    grab.held = static_cast<std::uint16_t>(((modifiers & 1) != 0 ? XCB_MOD_MASK_1 : 0) | ((modifiers & 2) != 0 ? XCB_MOD_MASK_CONTROL : 0) |
                                           ((modifiers & 4) != 0 ? XCB_MOD_MASK_SHIFT : 0));
    grab.pressed = std::move(pressed);
    ReleaseX11(id);
    for (const auto& [other, known] : Grabs())
        if (known.code == grab.code && known.held == grab.held)
            return false;
    static QSocketNotifier* const reader = [x] {
        auto* notifier = new QSocketNotifier(x->xcb_get_file_descriptor(x->connection), QSocketNotifier::Read, qApp);
        QObject::connect(notifier, &QSocketNotifier::activated, notifier, [x] { ReadKeys(*x); });
        return notifier;
    }();
    (void)reader;
    bool taken = true;
    for (const std::uint16_t lock : Locks)
        if (const Freed error(x->xcb_request_check(x->connection, x->xcb_grab_key_checked(x->connection, 0, x->screen->root, grab.held | lock, grab.code,
                                                                                         XCB_GRAB_MODE_ASYNC, XCB_GRAB_MODE_ASYNC)));
            error)
            taken = false;
    const xcb_keycode_t code = grab.code;
    const std::uint16_t held = grab.held;
    if (taken)
        Grabs()[id] = std::move(grab);
    else
        for (const std::uint16_t lock : Locks)
            x->xcb_ungrab_key(x->connection, code, x->screen->root, held | lock);
    x->xcb_flush(x->connection);
    return taken;
}

QtPortalShortcuts& Shortcuts()
{
    static QtPortalShortcuts* const shortcuts = new QtPortalShortcuts;
    return *shortcuts;
}

QString Trigger(std::uint32_t modifiers, std::uint32_t key)
{
    static const std::map<std::uint32_t, const char*> names = {
        {0x13, "Pause"}, {0x21, "Page_Up"}, {0x22, "Page_Down"}, {0x23, "End"}, {0x24, "Home"}, {0x25, "Left"}, {0x26, "Up"},
        {0x27, "Right"}, {0x28, "Down"}, {0x2C, "Print"}, {0x2D, "Insert"}, {0x2E, "Delete"}, {0x6A, "KP_Multiply"}, {0x6B, "KP_Add"},
        {0x6D, "KP_Subtract"}, {0x6E, "KP_Decimal"}, {0x6F, "KP_Divide"}, {0xBA, "semicolon"}, {0xBB, "equal"}, {0xBC, "comma"},
        {0xBD, "minus"}, {0xBE, "period"}, {0xBF, "slash"}, {0xC0, "grave"}, {0xDB, "bracketleft"}, {0xDC, "backslash"},
        {0xDD, "bracketright"}, {0xDE, "apostrophe"}};
    QString name;
    if (key >= 'A' && key <= 'Z')
        name = QChar(static_cast<ushort>(key + 0x20));
    else if (key >= '0' && key <= '9')
        name = QChar(static_cast<ushort>(key));
    else if (key >= 0x70 && key <= 0x87)
        name = QStringLiteral("F%1").arg(key - 0x70 + 1);
    else if (key >= 0x60 && key <= 0x69)
        name = QStringLiteral("KP_%1").arg(key - 0x60);
    else if (const auto found = names.find(key); found != names.end())
        name = QLatin1String(found->second);
    if (name.isEmpty())
        return name;
    return ((modifiers & 2) != 0 ? QStringLiteral("CTRL+") : QString()) + ((modifiers & 1) != 0 ? QStringLiteral("ALT+") : QString()) +
           ((modifiers & 4) != 0 ? QStringLiteral("SHIFT+") : QString()) + name;
}

bool Ask(const QString& program, const QStringList& arguments, QString* answer = nullptr)
{
    QProcess process;
    process.setProcessEnvironment(QtPlatformExternalEnvironment());
    process.start(program, arguments);
    if (!process.waitForFinished(5000) || process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0)
        return false;
    if (answer != nullptr)
        *answer = QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    return true;
}

enum class DesktopKind
{
    Gnome,
    Cinnamon,
    Mate,
    Plasma,
    Xfce,
    Other,
};
DesktopKind Kind()
{
    const QStringList names = QString::fromLocal8Bit(qgetenv("XDG_CURRENT_DESKTOP")).split(QLatin1Char(':'), Qt::SkipEmptyParts);
    for (const QString& name : names)
    {
        if (name == QLatin1String("KDE"))
            return DesktopKind::Plasma;
        if (name == QLatin1String("XFCE"))
            return DesktopKind::Xfce;
        if (name == QLatin1String("MATE"))
            return DesktopKind::Mate;
        if (name == QLatin1String("X-Cinnamon") || name == QLatin1String("Cinnamon"))
            return DesktopKind::Cinnamon;
        if (name == QLatin1String("GNOME") || name == QLatin1String("Unity") || name == QLatin1String("Budgie"))
            return DesktopKind::Gnome;
    }
    return DesktopKind::Other;
}

struct Settings
{
    QString schema;
    QStringList keys;
};
Settings SettingsOf(DesktopKind kind)
{
    switch (kind)
    {
    case DesktopKind::Mate: return {QStringLiteral("org.mate.background"), {QStringLiteral("picture-filename"), QStringLiteral("picture-options")}};
    case DesktopKind::Cinnamon:
        return {QStringLiteral("org.cinnamon.desktop.background"), {QStringLiteral("picture-uri"), QStringLiteral("picture-options")}};
    default:
        return {QStringLiteral("org.gnome.desktop.background"),
                {QStringLiteral("picture-uri"), QStringLiteral("picture-uri-dark"), QStringLiteral("picture-options")}};
    }
}
QString Quoted(const QString& text)
{
    return QLatin1Char('\'') + QString(text).replace(QLatin1Char('\\'), QLatin1String("\\\\")).replace(QLatin1Char('\''), QLatin1String("\\'")) +
           QLatin1Char('\'');
}
bool SetAll(const Settings& settings, const QJsonObject& values)
{
    bool all = true;
    for (const QString& key : settings.keys)
        if (values.contains(key))
        {
            const bool set = Ask(QStringLiteral("gsettings"), {QStringLiteral("set"), settings.schema, key, values[key].toString()});
            all = (set || key == QLatin1String("picture-uri-dark")) && all;
        }
    return all;
}

bool PlasmaScript(const QString& script, QString* printed = nullptr)
{
    QDBusMessage call = QDBusMessage::createMethodCall(QStringLiteral("org.kde.plasmashell"), QStringLiteral("/PlasmaShell"),
                                                       QStringLiteral("org.kde.PlasmaShell"), QStringLiteral("evaluateScript"));
    call.setArguments({script});
    const QDBusMessage answer = QDBusConnection::sessionBus().call(call, QDBus::Block, 5000);
    if (answer.type() != QDBusMessage::ReplyMessage)
        return false;
    if (printed != nullptr)
        *printed = answer.arguments().value(0).toString().trimmed();
    return true;
}
QString JsText(const QString& text)
{
    const QByteArray list = QJsonDocument(QJsonArray{text}).toJson(QJsonDocument::Compact);
    return QString::fromUtf8(list.mid(1, list.size() - 2));
}

QStringList XfceProperties(const QString& name)
{
    QString listed;
    if (!Ask(QStringLiteral("xfconf-query"), {QStringLiteral("-c"), QStringLiteral("xfce4-desktop"), QStringLiteral("-l")}, &listed))
        return {};
    QStringList found;
    for (const QString& line : listed.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
        if (line.trimmed().endsWith(QLatin1Char('/') + name))
            found << line.trimmed();
    return found;
}
bool XfceSet(const QString& property, const QString& value, const QString& type = QString())
{
    QStringList arguments = {QStringLiteral("-c"), QStringLiteral("xfce4-desktop"), QStringLiteral("-p"), property};
    if (!type.isEmpty())
        arguments << QStringLiteral("-n") << QStringLiteral("-t") << type;
    return Ask(QStringLiteral("xfconf-query"), arguments << QStringLiteral("-s") << value);
}

QByteArray Wallpaper()
{
    QJsonObject state;
    const DesktopKind kind = Kind();
    switch (kind)
    {
    case DesktopKind::Gnome:
    case DesktopKind::Cinnamon:
    case DesktopKind::Mate:
    {
        const Settings settings = SettingsOf(kind);
        for (const QString& key : settings.keys)
            if (QString value; Ask(QStringLiteral("gsettings"), {QStringLiteral("get"), settings.schema, key}, &value))
                state[key] = value;
        break;
    }
    case DesktopKind::Plasma:
    {
        QString printed;
        if (PlasmaScript(QStringLiteral("var all = desktops().map(function(d) { var one = {plugin: d.wallpaperPlugin};"
                                        "d.currentConfigGroup = ['Wallpaper', d.wallpaperPlugin, 'General'];"
                                        "one.image = String(d.readConfig('Image')); one.fill = String(d.readConfig('FillMode'));"
                                        "one.color = String(d.readConfig('Color')); return one; }); print(JSON.stringify(all));"),
                         &printed))
            if (const QJsonArray all = QJsonDocument::fromJson(printed.toUtf8()).array(); !all.isEmpty())
                state[QStringLiteral("desktops")] = all;
        break;
    }
    case DesktopKind::Xfce:
        for (const char* name : {"last-image", "image-style"})
            for (const QString& property : XfceProperties(QLatin1String(name)))
                if (QString value; Ask(QStringLiteral("xfconf-query"), {QStringLiteral("-c"), QStringLiteral("xfce4-desktop"), QStringLiteral("-p"), property}, &value))
                    state[property] = value;
        break;
    case DesktopKind::Other: break;
    }
    return state.isEmpty() ? QByteArray() : QJsonDocument(state).toJson(QJsonDocument::Compact);
}

bool RestoreWallpaper(const QByteArray& kept)
{
    const QJsonObject state = QJsonDocument::fromJson(kept).object();
    if (state.isEmpty())
        return false;
    const DesktopKind kind = Kind();
    switch (kind)
    {
    case DesktopKind::Gnome:
    case DesktopKind::Cinnamon:
    case DesktopKind::Mate: return SetAll(SettingsOf(kind), state);
    case DesktopKind::Plasma:
    {
        const QByteArray all = QJsonDocument(state[QStringLiteral("desktops")].toArray()).toJson(QJsonDocument::Compact);
        return PlasmaScript(QStringLiteral("var all = %1; desktops().forEach(function(d, i) { var one = all[Math.min(i, all.length - 1)];"
                                           "d.wallpaperPlugin = one.plugin; d.currentConfigGroup = ['Wallpaper', one.plugin, 'General'];"
                                           "if (one.image) d.writeConfig('Image', one.image); if (one.fill) d.writeConfig('FillMode', one.fill);"
                                           "if (one.color) d.writeConfig('Color', one.color); });")
                                .arg(QString::fromUtf8(all)));
    }
    case DesktopKind::Xfce:
    {
        bool all = true;
        for (auto one = state.begin(); one != state.end(); ++one)
            all = XfceSet(one.key(), one.value().toString()) && all;
        return all;
    }
    case DesktopKind::Other: break;
    }
    return false;
}

bool SetWallpaper(const QString& file, WallpaperStyle style)
{
    const QString address = QUrl::fromLocalFile(file).toString(QUrl::FullyEncoded);
    const auto pick = [style](auto center, auto tile, auto stretch) {
        return style == WallpaperStyle::Center ? center : style == WallpaperStyle::Tile ? tile : stretch;
    };
    const DesktopKind kind = Kind();
    switch (kind)
    {
    case DesktopKind::Gnome:
    case DesktopKind::Cinnamon:
    case DesktopKind::Mate:
    {
        QJsonObject values{{QStringLiteral("picture-uri"), Quoted(address)},
                           {QStringLiteral("picture-uri-dark"), Quoted(address)},
                           {QStringLiteral("picture-filename"), Quoted(file)},
                           {QStringLiteral("picture-options"), Quoted(QLatin1String(pick("centered", "wallpaper", "stretched")))}};
        return SetAll(SettingsOf(kind), values);
    }
    case DesktopKind::Plasma:
        return PlasmaScript(QStringLiteral("desktops().forEach(function(d) { d.wallpaperPlugin = 'org.kde.image';"
                                           "d.currentConfigGroup = ['Wallpaper', 'org.kde.image', 'General'];"
                                           "d.writeConfig('Image', ''); d.writeConfig('Image', %1); d.writeConfig('FillMode', %2); });")
                                .arg(JsText(address), QString::number(pick(6, 3, 0))));
    case DesktopKind::Xfce:
    {
        const QStringList images = XfceProperties(QStringLiteral("last-image"));
        if (images.isEmpty())
        {
            bool set = true;
            for (const QScreen* screen : QGuiApplication::screens())
            {
                const QString place = QStringLiteral("/backdrop/screen0/monitor%1/workspace0/").arg(screen->name());
                set = XfceSet(place + QStringLiteral("last-image"), file, QStringLiteral("string")) &&
                      XfceSet(place + QStringLiteral("image-style"), QString::number(pick(1, 2, 3)), QStringLiteral("int")) && set;
            }
            return set;
        }
        bool all = true;
        for (const QString& property : images)
            all = XfceSet(property, file) && all;
        for (const QString& property : XfceProperties(QStringLiteral("image-style")))
            all = XfceSet(property, QString::number(pick(1, 2, 3))) && all;
        return all;
    }
    case DesktopKind::Other:
    {
        QFile picture(file);
        if (!picture.open(QIODevice::ReadOnly))
            return false;
        QVariantMap results;
        return QtPortalRequest().Run(QStringLiteral("org.freedesktop.portal.Wallpaper"), QStringLiteral("SetWallpaperFile"),
                                     {QString(), QVariant::fromValue(QDBusUnixFileDescriptor(picture.handle()))},
                                     {{QStringLiteral("show-preview"), false}, {QStringLiteral("set-on"), QStringLiteral("background")}}, results);
    }
    }
    return false;
}

bool ClearWallpaper()
{
    const DesktopKind kind = Kind();
    switch (kind)
    {
    case DesktopKind::Gnome:
    case DesktopKind::Cinnamon:
    case DesktopKind::Mate: return SetAll(SettingsOf(kind), {{QStringLiteral("picture-options"), QStringLiteral("'none'")}});
    case DesktopKind::Plasma: return PlasmaScript(QStringLiteral("desktops().forEach(function(d) { d.wallpaperPlugin = 'org.kde.color'; });"));
    case DesktopKind::Xfce:
    {
        const QStringList styles = XfceProperties(QStringLiteral("image-style"));
        bool all = !styles.isEmpty();
        for (const QString& property : styles)
            all = XfceSet(property, QStringLiteral("0")) && all;
        return all;
    }
    case DesktopKind::Other: break;
    }
    return false;
}

bool ChoosePrinter(QWidget* owner, QPrinter& printer)
{
    QPrintDialog dialog(&printer, owner);
    dialog.setObjectName(QStringLiteral("pluginPrinterDialog"));
    dialog.setOptions(QAbstractPrintDialog::PrintToFile | QAbstractPrintDialog::PrintShowPageSize);
    return dialog.exec() == QPrintDialog::Accepted;
}
}

void FillDesktop(PluginDesktop& desktop)
{
    desktop.capture = [](QWidget*, DesktopArea area, bool cursor, QImage& picture) {
        return Wayland() ? CapturePortal(area, cursor, picture) : CaptureX11(area, cursor, picture);
    };
    desktop.takeKey = [](int id, std::uint32_t modifiers, std::uint32_t key, std::function<void()> pressed) {
        if (!Wayland())
            return TakeX11(id, modifiers, key, std::move(pressed));
        const QString trigger = Trigger(modifiers, key);
        return !trigger.isEmpty() && QtPortalShortcuts::Offered() &&
               Shortcuts().Take(id, trigger, QCoreApplication::applicationName(), std::move(pressed));
    };
    desktop.releaseKey = [](int id) {
        if (Wayland())
            Shortcuts().Release(id);
        else
            ReleaseX11(id);
    };
    desktop.wallpaper = &Wallpaper;
    desktop.restoreWallpaper = &RestoreWallpaper;
    desktop.setWallpaper = &SetWallpaper;
    desktop.clearWallpaper = &ClearWallpaper;
    desktop.hasStyle = [](WallpaperStyle) { return Kind() != DesktopKind::Other; };
    desktop.choosePrinter = &ChoosePrinter;
}
}
