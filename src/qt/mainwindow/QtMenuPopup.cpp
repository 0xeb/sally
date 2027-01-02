// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtMenuPopup.h"
#include "../platform/QtDpiImage.h"

#include "../platform/QtShellIcons.h"
#include "common/ui/PngPixels.h"
#include "common/ui/MenuItemColumns.h"
#include "common/ui/MenuKeys.h"
#include "common/PaneViewport.h"
#include "resource.rh2"

#include <QApplication>
#include <QGuiApplication>
#include <QWindow>
#include <QCursor>
#include <QFile>
#include <QTime>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <QPainter>

#include <algorithm>

namespace sally::qt
{
namespace
{
QColor Color(SalRgb c)
{
    return QColor(c.R, c.G, c.B);
}

void Fill(QImage& image, int x, int y, int w, int h, SalRgb c)
{
    QPainter(&image).fillRect(x, y, w, h, Color(c));
}

std::pair<quint64, QPoint> swallowedPress;

QString Rect(const QRect& r)
{
    return QString("%1,%2 %3x%4").arg(r.x()).arg(r.y()).arg(r.width()).arg(r.height());
}
}

std::function<void(unsigned)>& MenuCommandHandler()
{
    static std::function<void(unsigned)> handler;
    return handler;
}

void QtSetMenuCommandHandler(std::function<void(unsigned id)> handler)
{
    MenuCommandHandler() = std::move(handler);
}

namespace
{
bool& MenuHelpMode()
{
    static bool on = false;
    return on;
}
bool Choosable(const QtMenuPopupRow& row)
{
    if (row.separator)
        return false;
    return !row.unavailable || (MenuHelpMode() && (!row.submenu || row.id != 0));
}
}

void QtSetMenuHelpMode(bool on)
{
    MenuHelpMode() = on;
}

void QtPostMenuCommand(unsigned id)
{
    if (id != 0 && MenuCommandHandler())
        QTimer::singleShot(0, [id] {
            if (MenuCommandHandler())
                MenuCommandHandler()(id);
        });
}

void QtMenuTrace(const QString& line)
{
    static const QString path = qEnvironmentVariable("SALLY_MENU_TRACE");
    if (path.isEmpty())
        return;
    static QFile file(path);
    if (!file.isOpen() && !file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text))
        return;
    file.write((QTime::currentTime().toString("HH:mm:ss.zzz") + " " + line + "\n").toUtf8());
    file.flush();
}

void QtMenuPopup::CloseFor(const char* reason)
{
    QtMenuTrace(QString("close %1 (%2)").arg(QString::fromStdWString(opener_)).arg(reason));
    close();
}

QtMenuPopup::~QtMenuPopup()
{
    if (submenu_ != nullptr)
    {
        QtMenuPopup* submenu = submenu_;
        submenu_ = nullptr;
        delete submenu;
    }
    if (parentPopup_ != nullptr && parentPopup_->submenu_ == this)
    {
        parentPopup_->submenu_ = nullptr;
        parentPopup_->submenuRow_ = -1;
    }
}

QImage QtMenuPopup::ArrowGlyph(const QtMenuFontSpec& menuFont, const std::string& file)
{
    const int size = MenuPopupArrowSize(MenuPopupRowHeight(QtGdiText(menuFont).Metrics().height));
    std::vector<unsigned char> ink;
    if (QtMenuArrowGlyph(size, ink))
    {
        QImage image(size, size, QImage::Format_RGB32);
        for (int y = 0; y < size; y++)
            for (int x = 0; x < size; x++)
                image.setPixel(x, y, ink[static_cast<size_t>(y) * size + x] ? 0xFF000000u : 0xFFFFFFFFu);
        return image;
    }
    QFile png(QString::fromStdString(file));
    if (file.empty() || !png.open(QIODevice::ReadOnly))
        return QImage();
    const QByteArray data = png.readAll();
    int w = 0, h = 0;
    std::vector<std::uint32_t> pixels;
    if (!DecodePngPixels(data.constData(), static_cast<size_t>(data.size()), 0, w, h, pixels))
        return QImage();
    QImage image(w, h, QImage::Format_RGB32);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++)
            image.setPixel(x, y, 0xFF000000u | pixels[static_cast<size_t>(y) * w + x]);
    return image;
}

QtMenuPopup::QtMenuPopup(const std::wstring& opener, const std::vector<QtMenuPopupRow>& rows, const QtMenuFontSpec& font,
                         bool hideAccel, const QtMenuPopupColors& colors, std::shared_ptr<const QtToolBarImages> images,
                         const QImage& arrow, const std::wstring& openAction, const std::wstring& executeAction,
                         QWidget* parent)
    : QWidget(parent, Qt::Popup | Qt::FramelessWindowHint),
      opener_(opener),
      text_(font),
      hideAccel_(hideAccel),
      colors_(colors),
      images_(std::move(images)),
      arrow_(arrow),
      openAction_(openAction),
      executeAction_(executeAction),
      font_(font),
      parentPopup_(dynamic_cast<QtMenuPopup*>(parent))
{
    lastHover_ = QCursor::pos();
    submenuTimer_.setSingleShot(true);
    submenuTimer_.setInterval(400);
    QObject::connect(&submenuTimer_, &QTimer::timeout, this, [this] {
        QtMenuTrace(QString("delay over in %1: row %2").arg(QString::fromStdWString(opener_)).arg(selected_));
        OpenSubmenu();
    });
    setAttribute(Qt::WA_DeleteOnClose);
    setAttribute(Qt::WA_ShowWithoutActivating);
    setCursor(Qt::ArrowCursor);
    qApp->installEventFilter(this);
    for (const QtMenuPopupRow& spec : rows)
    {
        Row row;
        row.spec = spec;
        rows_.push_back(row);
    }
    Layout();
}

void QtMenuPopup::SetThreeColumns()
{
    threeColumns_ = true;
    Layout();
}

void QtMenuPopup::SetMinWidth(int width)
{
    minWidth_ = std::max(0, width - 2 * MenuPopupFrame);
    Layout();
}

void QtMenuPopup::Layout()
{
    rowHeight_ = MenuPopupRowHeight(text_.Metrics().height);
    auto part = [](const std::wstring& text, const MenuItemColumnSpan& span) {
        return span.present ? text.substr(span.begin, span.length) : std::wstring();
    };
    widestKey_ = 0;
    for (Row& row : rows_)
    {
        if (row.spec.separator)
            continue;
        const MenuItemColumns columns = SplitMenuItemColumns(row.spec.text.c_str(), threeColumns_);
        row.label = part(row.spec.text, columns.l1);
        row.name = part(row.spec.text, columns.l2);
        row.shortcut = part(row.spec.text, columns.r);
        row.key = columns.l1.present;
        if (row.spec.isDefault && bold_ == nullptr)
        {
            QtMenuFontSpec bold = font_;
            bold.weight = 700;
            bold_ = std::make_unique<QtGdiText>(bold);
            setProperty("defaultRow", QString::fromStdWString(row.spec.text));
        }
        auto width = [&](const std::wstring& text) {
            return text.empty() ? 0 : row.spec.isDefault && bold_ ? bold_->TextWidth(text) : text_.TextWidth(text);
        };
        row.labelWidth = width(row.label);
        row.nameWidth = width(row.name);
        row.shortcutWidth = width(row.shortcut);
        if (threeColumns_ && row.key)
            widestKey_ = std::max(widestKey_, row.labelWidth);
    }
    setProperty("widestKey", widestKey_);
    if (threeColumns_)
    {
        QStringList rawRows;
        rawRows.reserve(static_cast<int>(rows_.size()));
        for (const Row& row : rows_)
            if (!row.spec.separator)
                rawRows.push_back(QString::fromStdWString(row.spec.text));
        setProperty("rawRows", rawRows.join(QChar('\n')));
    }
    int widest = 0;
    int ownerWidest = 0;
    bool anySeparator = false;
    int y = 0;
    for (Row& row : rows_)
    {
        row.y = y;
        if (row.spec.separator)
        {
            row.height = MenuPopupSeparatorHeight;
            anySeparator = true;
        }
        else if (row.spec.ownerDrawn)
        {
            int w = rowHeight_, h = rowHeight_;
            if (row.spec.measure)
                row.spec.measure(w, h);
            row.height = h;
            ownerWidest = std::max(ownerWidest, w + rowHeight_);
        }
        else
        {
            row.height = rowHeight_;
            if (row.spec.callbackIcon && row.spec.measure)
            {
                int w = rowHeight_, h = rowHeight_;
                row.spec.measure(w, h);
                row.height = std::max(rowHeight_, h);
            }
            widest = std::max(widest, threeColumns_ ? MenuPopupThreeColumnsWidth(row.key, widestKey_, !row.name.empty(),
                                                                                row.nameWidth, !row.shortcut.empty(),
                                                                                row.shortcutWidth, rowHeight_)
                                                    : MenuPopupColumnsWidth(!row.label.empty(), row.labelWidth,
                                                                            !row.shortcut.empty(), row.shortcutWidth,
                                                                            rowHeight_));
        }
        y += row.height;
    }
    totalHeight_ = y;
    visibleHeight_ = y;
    scrollY_ = 0;
    width_ = std::max({minWidth_, MenuPopupClientWidth(widest, anySeparator, rowHeight_), ownerWidest});
    resize(WindowSize());
}

void QtMenuPopup::Emboss(QImage& image, const std::vector<unsigned char>& ink, int size, int x, int y) const
{
    const QSize bounds = LogicalImageSize(image);
    for (int pass = 0; pass < 2; pass++)
    {
        const int dx = pass == 0 ? x + 1 : x, dy = pass == 0 ? y + 1 : y;
        const SalRgb c = pass == 0 ? colors_.system.Hilight : colors_.system.GrayText;
        for (int row = 0; row < size; row++)
            for (int col = 0; col < size; col++)
                if (ink[static_cast<size_t>(row) * size + col] && dx + col < bounds.width() && dy + row < bounds.height())
                    SetLogicalPixel(image, dx + col, dy + row, qRgb(c.R, c.G, c.B));
    }
}

void QtMenuPopup::DrawMark(QImage& image, int index, bool grayed, int offset, int rowY) const
{
    static const QImage marks = QImage(QStringLiteral(":/sally/menu-marks")).convertToFormat(QImage::Format_RGB32);
    if (marks.isNull())
        return;
    std::vector<unsigned char> ink(16 * 16, 0);
    for (int y = 0; y < 16; y++)
        for (int x = 0; x < 16; x++)
        {
            const QRgb px = marks.pixel(index * 16 + x, y) & 0xFFFFFF;
            if (px == 0xFF00FF)
                continue;
            ink[static_cast<size_t>(y) * 16 + x] = 1;
            if (!grayed)
                SetLogicalPixel(image, offset + 2 + x, rowY + offset + 2 + y, 0xFF000000u | px);
        }
    if (grayed)
        Emboss(image, ink, 16, 1 + offset, rowY + 1 + offset);
}

void QtMenuPopup::PaintRow(QImage& image, const Row& row, bool selected) const
{
    const MenuPopupPalette& p = colors_.theme;
    if (row.spec.separator)
    {
        Fill(image, 0, row.y, width_, row.height, p.NormalBk);
        const int y = MenuPopupSeparatorY(row.y, row.height);
        Fill(image, 2, y, width_ - 2 * 2, 1, colors_.system.GrayText);
        Fill(image, 2, y + 1, width_ - 2 * 2, 1, colors_.system.Hilight);
        return;
    }
    const bool grayed = row.spec.unavailable;
    if (row.spec.ownerDrawn)
    {
        Fill(image, 0, row.y, width_, row.height, p.NormalBk);
        ShellDraw(image, row, 0, selected);
    }
    else
    {
        const bool ownIcon = row.spec.icon.IsValid();
        const bool icon = ownIcon || (row.spec.imageIndex != -1 && images_ != nullptr);
        const bool shellBitmap = !icon && !row.spec.checked && !row.spec.bitmap.empty() && row.spec.bitmapWidth > 0;
        const bool markCell = icon || row.spec.checked || shellBitmap;
        Fill(image, 0, row.y, width_, row.height, p.NormalBk);
        if (selected)
            Fill(image, markCell ? rowHeight_ + 1 : 0, row.y, width_ - (markCell ? rowHeight_ + 1 : 0), row.height,
                 p.SelectedBk);
        if (selected && markCell && !(row.spec.checked && !grayed))
        {
            Fill(image, 0, row.y, rowHeight_ - 1, 1, colors_.system.Hilight);
            Fill(image, 0, row.y, 1, rowHeight_ - 1, colors_.system.Hilight);
            Fill(image, rowHeight_ - 1, row.y, 1, rowHeight_, colors_.system.GrayText);
            Fill(image, 0, row.y + rowHeight_ - 1, rowHeight_, 1, colors_.system.GrayText);
        }
        if (row.spec.checked && !grayed)
        {
            for (int yy = 1; yy < rowHeight_ && !selected; yy++)
                for (int xx = 1; xx < rowHeight_; xx++)
                {
                    const SalRgb c = (xx + yy) % 2 == 1 ? p.Hilight : p.NormalBk;
                    SetLogicalPixel(image, xx, row.y + yy, qRgb(c.R, c.G, c.B));
                }
            Fill(image, 0, row.y, rowHeight_ - 1, 1, colors_.system.GrayText);
            Fill(image, 0, row.y, 1, rowHeight_ - 1, colors_.system.GrayText);
            Fill(image, rowHeight_ - 1, row.y, 1, rowHeight_, colors_.system.Hilight);
            Fill(image, 0, row.y + rowHeight_ - 1, rowHeight_, 1, colors_.system.Hilight);
        }
        if (icon || row.spec.checked)
        {
            const int size = icon && !ownIcon ? images_->IconSize() : 16;
            const int offset = MenuPopupIconOffset(rowHeight_, size);
            if (ownIcon && !grayed)
            {
                const int x = offset + 2, y = row.y + offset + 2;
                std::vector<SalRgb> cell(static_cast<size_t>(size) * size);
                for (int yy = 0; yy < size; yy++)
                    for (int xx = 0; xx < size; xx++)
                    {
                        const QRgb px = LogicalPixel(image, x + xx, y + yy);
                        cell[static_cast<size_t>(yy) * size + xx] = {static_cast<unsigned char>(qRed(px)),
                                                                     static_cast<unsigned char>(qGreen(px)),
                                                                     static_cast<unsigned char>(qBlue(px))};
                    }
                if (row.spec.iconViaList ? QtDrawAlphaListIcon(row.spec.icon, true, cell) : QtDrawIcon(row.spec.icon, cell))
                    for (int yy = 0; yy < size; yy++)
                        for (int xx = 0; xx < size; xx++)
                        {
                            const SalRgb px = cell[static_cast<size_t>(yy) * size + xx];
                            SetLogicalPixel(image, x + xx, y + yy, qRgb(px.R, px.G, px.B));
                        }
            }
            else if (ownIcon)
            {
                std::vector<unsigned char> ink(static_cast<size_t>(size) * size);
                for (size_t i = 0; i < ink.size() && i < row.spec.icon.mask.size(); i++)
                    ink[i] = row.spec.icon.mask[i] == 0 ? 1 : 0;
                Emboss(image, ink, size, 1 + offset, row.y + 1 + offset);
            }
            else if (icon && grayed)
                Emboss(image, images_->Ink(row.spec.imageIndex), size, 1 + offset, row.y + 1 + offset);
            else if (icon)
                images_->Draw(image, row.spec.imageIndex, offset + 2, row.y + offset + 2, false,
                              row.spec.checked);
            else
                DrawMark(image, row.spec.radio ? 1 : 0, grayed, offset, row.y);
        }
        if (shellBitmap)
            DrawShellBitmap(image, row);
        if (row.spec.callbackIcon)
            ShellDraw(image, row, 2, selected);
        const QtGdiText& font = RowText(row);
        const int textY = row.y + (row.height - font.Metrics().height) / 2;
        auto draw = [&](const std::wstring& text, int x, bool hidePrefix)
        {
            if (grayed && selected)
                font.Draw(image, x, textY, text, Color(p.NormalBk), hidePrefix);
            else if (grayed)
            {
                font.Draw(image, x + 1, textY + 1, text, Color(p.Hilight), hidePrefix);
                font.Draw(image, x, textY, text, Color(p.GrayText), hidePrefix);
            }
            else
                font.Draw(image, x, textY, text, Color(selected ? p.SelectedText : p.NormalText), hidePrefix);
        };
        if (!row.label.empty())
            draw(row.label, MenuPopupLabelX(rowHeight_), hideAccel_);
        if (!row.name.empty())
            draw(row.name, rowHeight_ + 1 + MenuPopupNameColumnX(widestKey_, row.key), false);
        if (!row.shortcut.empty())
            draw(row.shortcut, MenuPopupShortcutX(width_, row.shortcutWidth, rowHeight_), false);
    }
    if (row.spec.submenu && !arrow_.isNull())
    {
        const int w = arrow_.width();
        std::vector<unsigned char> ink(static_cast<size_t>(w) * w);
        for (int yy = 0; yy < w; yy++)
            for (int xx = 0; xx < w; xx++)
                ink[static_cast<size_t>(yy) * w + xx] = qGray(arrow_.pixel(xx, yy)) < 128 ? 1 : 0;
        const int x = width_ - w, y = row.y + (row.height - w) / 2;
        const SalRgb ink1 = grayed ? colors_.system.GrayText : selected ? colors_.system.SelectedText
                                                                         : colors_.system.NormalText;
        if (grayed && !selected)
            Emboss(image, ink, w, x, y);
        else
            for (int yy = 0; yy < w; yy++)
                for (int xx = 0; xx < w; xx++)
                    if (ink[static_cast<size_t>(yy) * w + xx])
                        SetLogicalPixel(image, x + xx, y + yy, qRgb(ink1.R, ink1.G, ink1.B));
    }
}

void QtMenuPopup::DrawShellBitmap(QImage& image, const Row& row) const
{
    const int w = row.spec.bitmapWidth, h = row.spec.bitmapHeight;
    const int cell = rowHeight_ - 2;
    const int xO = (cell - w) / 2, yO = (cell - w) / 2;
    const int top = row.y + (row.height > rowHeight_ ? (row.height - rowHeight_) / 2 : 0);
    const int constant = row.spec.unavailable ? 128 : 255;
    for (int yy = 0; yy < w; yy++)
        for (int xx = 0; xx < w; xx++)
        {
            const int sy = h > 0 ? yy * h / w : 0;
            const std::uint32_t s = row.spec.bitmap[static_cast<size_t>(sy) * w + xx];
            const int a = static_cast<int>(s >> 24) * constant / 255;
            const int sr = static_cast<int>((s >> 16) & 0xFF) * constant / 255, sg = static_cast<int>((s >> 8) & 0xFF) * constant / 255,
                      sb = static_cast<int>(s & 0xFF) * constant / 255;
            const int dx = 1 + xO + xx, dy = top + 1 + yO + yy;
            const QRgb d = LogicalPixel(image, dx, dy);
            SetLogicalPixel(image, dx, dy,
                            qRgb(sr + qRed(d) * (255 - a) / 255, sg + qGreen(d) * (255 - a) / 255, sb + qBlue(d) * (255 - a) / 255));
        }
}

void QtMenuPopup::ShellDraw(QImage& image, const Row& row, int x, bool selected) const
{
    if (!row.spec.draw)
        return;
    const int w = width_, h = row.height;
    std::vector<std::uint32_t> pixels(static_cast<size_t>(w) * h);
    for (int yy = 0; yy < h; yy++)
        for (int xx = 0; xx < w; xx++)
            pixels[static_cast<size_t>(yy) * w + xx] = LogicalPixel(image, xx, row.y + yy) & 0xFFFFFFu;
    QtMenuPopupRow::DrawRequest request;
    request.x = x;
    request.width = w - x;
    request.height = h;
    request.selected = selected;
    const MenuPopupPalette& p = colors_.theme;
    request.text = selected ? p.SelectedText : p.NormalText;
    request.background = selected ? p.SelectedBk : p.NormalBk;
    request.font = font_;
    if (row.spec.isDefault)
        request.font.weight = 700;
    row.spec.draw(pixels, w, request);
    for (int yy = 0; yy < h; yy++)
        for (int xx = 0; xx < w; xx++)
            SetLogicalPixel(image, xx, row.y + yy, 0xFF000000u | pixels[static_cast<size_t>(yy) * w + xx]);
}

bool QtMenuPopup::InChain(const QPoint& global) const
{
    return geometry().contains(global) || (submenu_ != nullptr && submenu_->isVisible() && submenu_->InChain(global));
}

void QtMenuPopup::SelectFirst()
{
    Select(rows_.empty() ? -1 : 0);
}

void QtMenuPopup::Select(int row)
{
    selected_ = row >= 0 && row < static_cast<int>(rows_.size()) ? row : -1;
    if (selected_ >= 0 && visibleHeight_ < totalHeight_)
    {
        const auto& item = rows_[static_cast<size_t>(selected_)];
        scrollY_ = std::clamp(scrollY_, item.y + item.height - visibleHeight_, item.y);
    }
    selectedByMouse_ = false;
    update();
}

void QtMenuPopup::LimitHeight(int height)
{
    if (height >= WindowSize().height() || height < rowHeight_ + 2 * MenuPopupFrame)
        return;
    visibleHeight_ = ((height - 2 * MenuPopupFrame) / rowHeight_) * rowHeight_;
    resize(WindowSize());
    Select(selected_);
}

void QtMenuPopup::wheelEvent(QWheelEvent* event)
{
    if (totalHeight_ == visibleHeight_ || !event->angleDelta().y())
        return QWidget::wheelEvent(event);
    const int rows = PaneWheelLines(wheel_, event->angleDelta().y(), 1);
    if (rows == 0)
    {
        event->accept();
        return;
    }
    if (submenu_)
        submenu_->CloseFor("scroll");
    scrollY_ = std::clamp(scrollY_ - rows * rowHeight_, 0, totalHeight_ - visibleHeight_);
    lastHover_ = {-1, -1};
    Hover(event->globalPosition().toPoint());
    update();
    event->accept();
}

bool QtMenuPopup::Key(int key)
{
    const int count = static_cast<int>(rows_.size());
    auto next = [&](int from, int step) {
        for (int i = 1; i <= count; i++)
        {
            const int r = ((from == -1 ? (step > 0 ? -1 : count) : from) + step * i + count * 2) % count;
            if (!rows_[static_cast<size_t>(r)].spec.separator)
                return r;
        }
        return from;
    };
    int select = selected_;
    switch (key)
    {
    case Qt::Key_Down:
    case Qt::Key_Up:
        if (count == 0)
            return true;
        select = next(selected_, key == Qt::Key_Down ? 1 : -1);
        break;
    case Qt::Key_Home:
        select = count > 0 ? 0 : -1;
        break;
    case Qt::Key_End:
        select = count - 1;
        break;
    case Qt::Key_Right:
    case Qt::Key_Return:
        if (selected_ >= 0 && rows_[static_cast<size_t>(selected_)].spec.submenu &&
            !rows_[static_cast<size_t>(selected_)].spec.unavailable &&
            !rows_[static_cast<size_t>(selected_)].spec.children.empty())
        {
            submenuTimer_.stop();
            OpenSubmenu(true);
            return true;
        }
        if (key == Qt::Key_Right)
        {
            QtMenuPopup* root = this;
            while (root->parentPopup_ != nullptr)
                root = root->parentPopup_;
            if (root->switchLabel_)
                root->switchLabel_(1);
        }
        else
        {
            QtMenuPopup* root = this;
            while (root->parentPopup_ != nullptr)
                root = root->parentPopup_;
            unsigned id = selected_ >= 0 ? rows_[static_cast<size_t>(selected_)].spec.id : 0;
#ifdef Q_OS_WIN
            if (id == CM_DEFAULT_SHELL && !MenuHelpMode() && (QGuiApplication::queryKeyboardModifiers() & Qt::ShiftModifier))
                id = CM_DEFAULT_SHELL_ADMIN;
#endif
            const std::function<void(unsigned)> chosen = root->chosen_;
            root->CloseFor("Return on a command");
            if (id != 0 && chosen)
                QTimer::singleShot(0, [chosen, id] { chosen(id); });
            else if (id != 0 && MenuCommandHandler())
                QTimer::singleShot(0, [id] { MenuCommandHandler()(id); });
        }
        return true;
    case Qt::Key_Left:
    case Qt::Key_Escape:
        if (parentPopup_ != nullptr)
            CloseFor("Left or Escape in a submenu");
        else if (key == Qt::Key_Left)
        {
            if (switchLabel_)
                switchLabel_(-1);
        }
        else
        {
            if (switchLabel_)
                switchLabel_(0);
            CloseFor("Escape");
        }
        return true;
    default:
        return false;
    }
    if (select != selected_)
    {
        Select(select);
        submenuTimer_.stop();
    }
    return true;
}

void QtMenuPopup::Letter(wchar_t key)
{
    std::vector<const wchar_t*> texts(rows_.size(), nullptr);
    for (size_t i = 0; i < rows_.size(); i++)
        if (Choosable(rows_[i].spec))
            texts[i] = rows_[i].spec.text.c_str();
    auto upper = [](wchar_t c) { return static_cast<wchar_t>(QChar(static_cast<char16_t>(c)).toUpper().unicode()); };
    const int first = FindMenuRowByKey(texts, selected_, key, upper);
    if (first == -1)
        return;
    const int next = FindMenuRowByKey(texts, first, key, upper);
    Select(first);
    submenuTimer_.stop();
    if (next == first)
        Key(Qt::Key_Return);
}

int QtMenuPopup::RowAt(const QPoint& global) const
{
    if (!geometry().contains(global))
        return -1;
    const QPoint c = global - geometry().topLeft() - QPoint(MenuPopupFrame, MenuPopupFrame);
    if (c.y() < 0 || c.y() >= visibleHeight_)
        return -1;
    for (size_t i = 0; i < rows_.size(); i++)
        if (c.x() >= 0 && c.x() < width_ && c.y() + scrollY_ >= rows_[i].y && c.y() + scrollY_ < rows_[i].y + rows_[i].height &&
            Choosable(rows_[i].spec))
            return static_cast<int>(i);
    return -1;
}

void QtMenuPopup::Click(const QPoint& global, bool press)
{
    Hover(global);
    const int row = RowAt(global);
    if (row < 0 || row != selected_)
        return;
    const QtMenuPopupRow& spec = rows_[static_cast<size_t>(row)].spec;
    if (spec.submenu)
    {
        if (press)
        {
            submenuTimer_.stop();
            OpenSubmenu(false);
        }
        return;
    }
    if (!press)
        Key(Qt::Key_Return);
}

void QtMenuPopup::Hover(const QPoint& global)
{
    if (global == lastHover_)
        return;
    lastHover_ = global;
    if (submenu_ != nullptr && submenu_->isVisible() && submenu_->InChain(global))
    {
        submenuTimer_.stop();
        if (selected_ != submenuRow_)
        {
            QtMenuTrace(QString("back to the open submenu's row in %1").arg(QString::fromStdWString(opener_)));
            selected_ = submenuRow_;
            selectedByMouse_ = true;
            update();
        }
        return;
    }
    const int row = RowAt(global);
    if (!geometry().contains(global) && (InChain(global) || submenu_ != nullptr || !selectedByMouse_))
        return;
    if (row == selected_)
        return;
    QtMenuTrace(QString("hover %1 at %2,%3: row %4 -> %5 (geometry %6)")
                    .arg(QString::fromStdWString(opener_)).arg(global.x()).arg(global.y()).arg(selected_).arg(row)
                    .arg(Rect(geometry())));
    selected_ = row;
    selectedByMouse_ = true;
    update();
    submenuTimer_.start();
}

void QtMenuPopup::OpenSubmenu(bool selectFirst)
{
    if (submenu_ != nullptr && submenu_->isVisible() && submenuRow_ == selected_)
        return;
    if (submenu_ != nullptr)
        submenu_->CloseFor("the selection moved to another row");
    submenuRow_ = -1;
    if (selected_ >= 0 && rows_[static_cast<size_t>(selected_)].spec.submenu && rows_[static_cast<size_t>(selected_)].spec.fill)
        rows_[static_cast<size_t>(selected_)].spec.children = rows_[static_cast<size_t>(selected_)].spec.fill();
    if (selected_ < 0 || !rows_[static_cast<size_t>(selected_)].spec.submenu ||
        rows_[static_cast<size_t>(selected_)].spec.children.empty())
        return;
    const Row& row = rows_[static_cast<size_t>(selected_)];
    const QPoint at = geometry().topLeft() + QPoint(MenuPopupFrame + width_, row.y - scrollY_);
    submenu_ = new QtMenuPopup(row.label, row.spec.children, font_, hideAccel_, colors_, images_, arrow_, openAction_,
                               executeAction_, this);
    submenu_->setObjectName("menuPopup");
    submenu_->SetExclude(QRect(geometry().topLeft() + QPoint(MenuPopupFrame, MenuPopupFrame + row.y - scrollY_), QSize(width_, row.height)));
    submenuRow_ = selected_;
    submenu_->move(at);
    if (selectFirst)
        submenu_->SelectFirst();
    submenu_->show();
    QtMenuTrace(QString("open %1 at %2").arg(QString::fromStdWString(row.label)).arg(Rect(submenu_->geometry())));
}

void QtMenuPopup::hideEvent(QHideEvent* event)
{
    QtMenuTrace(QString("hidden %1 (spontaneous %2)").arg(QString::fromStdWString(opener_)).arg(event->spontaneous()));
    if (submenu_ != nullptr)
        submenu_->CloseFor("its parent hidden");
    QWidget::hideEvent(event);
}

void QtMenuPopup::OpenContext(int row, const QPoint& global)
{
    if (row < 0 || rows_[static_cast<size_t>(row)].spec.separator)
        return;
    std::function<void()> open = context_(rows_[static_cast<size_t>(row)].spec.id, global);
    if (!open)
        return;
    CloseFor("a row's own menu");
    QTimer::singleShot(0, std::move(open));
}

bool QtMenuPopup::eventFilter(QObject* watched, QEvent* event)
{
    if (isVisible() && event->type() == QEvent::KeyPress && (submenu_ == nullptr || !submenu_->isVisible()))
    {
        const QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
        static std::pair<quint64, int> handled{0, 0};
        const std::pair<quint64, int> press{keyEvent->timestamp(), keyEvent->key()};
        if (press == handled)
            return true;
        if (context_ && (keyEvent->key() == Qt::Key_Menu ||
                         (keyEvent->key() == Qt::Key_F10 && keyEvent->modifiers().testFlag(Qt::ShiftModifier))))
        {
            handled = press;
            if (selected_ >= 0)
            {
                const Row& row = rows_[static_cast<size_t>(selected_)];
                OpenContext(selected_, geometry().topLeft() + QPoint(MenuPopupFrame, MenuPopupFrame + row.y + row.height - scrollY_));
            }
            return true;
        }
        const QString text = keyEvent->text();
        wchar_t letter = 0;
        if (text.size() == 1 && text[0].isPrint() && !text[0].isSpace())
            letter = static_cast<wchar_t>(text[0].unicode());
        else if (keyEvent->key() >= Qt::Key_A && keyEvent->key() <= Qt::Key_Z)
            letter = static_cast<wchar_t>(L'A' + (keyEvent->key() - Qt::Key_A));
        if (letter != 0)
        {
            Letter(letter);
            handled = press;
            return true;
        }
        if (Key(keyEvent->key()))
        {
            handled = press;
            return true;
        }
        return false;
    }
    if (!isVisible() || (event->type() != QEvent::MouseButtonPress && event->type() != QEvent::MouseMove &&
                         event->type() != QEvent::MouseButtonRelease))
        return false;
    QWidget* widget = qobject_cast<QWidget*>(watched);
    if (widget == nullptr)
        return false;
    const QPoint global = static_cast<QMouseEvent*>(event)->globalPosition().toPoint();
    if (event->type() == QEvent::MouseMove)
    {
        if (parentPopup_ == nullptr && global != lastHover_)
            QtMenuTrace(QString("move %1,%2 to %3").arg(global.x()).arg(global.y()).arg(widget->objectName()));
        Hover(global);
        return false;
    }
    if (geometry().contains(global))
    {
        const std::tuple<quint64, int, QPoint> click{static_cast<QMouseEvent*>(event)->timestamp(), event->type(), global};
        if (click != lastClick_)
        {
            lastClick_ = click;
            if (context_ && static_cast<QMouseEvent*>(event)->button() == Qt::RightButton)
            {
                Hover(global);
                if (event->type() == QEvent::MouseButtonRelease)
                    OpenContext(RowAt(global), global);
                return true;
            }
            Click(global, event->type() == QEvent::MouseButtonPress);
        }
        return true;
    }
    if (event->type() == QEvent::MouseButtonRelease || InChain(global))
        return false;
    if (exclude_.contains(global))
        swallowedPress = {static_cast<QMouseEvent*>(event)->timestamp(), global};
    QtMenuTrace(QString("press outside %1 at %2,%3").arg(QString::fromStdWString(opener_)).arg(global.x()).arg(global.y()));
    CloseFor(exclude_.contains(global) ? "a press on its opener" : "a press outside");
    if (!exclude_.contains(global) && QGuiApplication::platformName() == QLatin1String("xcb"))
        ReplayPress(*static_cast<QMouseEvent*>(event));
    return exclude_.contains(global);
}

void QtMenuPopup::ReplayPress(const QMouseEvent& press)
{
    const QPoint global = press.globalPosition().toPoint();
    QWidget* under = QApplication::widgetAt(global);
    if (under == nullptr || under->window() == window())
        return;
    QWindow* target = under->window()->windowHandle();
    if (target == nullptr || !target->geometry().contains(global))
        return;
    const QPointF local = target->mapFromGlobal(QPointF(global));
    auto* replayed = new QMouseEvent(QEvent::MouseButtonPress, local, local, QPointF(global), press.button(),
                                     press.buttons(), press.modifiers(), press.pointingDevice());
    replayed->setTimestamp(press.timestamp());
    QCoreApplication::postEvent(target, replayed);
}

bool QtMenuPopup::SwallowedPress(const QMouseEvent* event)
{
    return swallowedPress.first == event->timestamp() && swallowedPress.second == event->globalPosition().toPoint();
}

void QtMenuPopup::paintEvent(QPaintEvent*)
{
    const QSize winSize = WindowSize();
    const qreal dpr = devicePixelRatioF();
    QImage window = MakePaintImage(winSize, dpr);
    window.fill(Color(colors_.theme.Border));
    Fill(window, MenuPopupBorder, MenuPopupBorder, winSize.width() - 2 * MenuPopupBorder,
         winSize.height() - 2 * MenuPopupBorder, colors_.theme.NormalBk);
    QImage client = MakePaintImage(width_, std::max(1, totalHeight_), dpr);
    client.fill(Color(colors_.theme.NormalBk));
    for (size_t i = 0; i < rows_.size(); i++)
        PaintRow(client, rows_[i], static_cast<int>(i) == selected_);
    QPainter painter(&window);
    painter.setClipRect(MenuPopupFrame, MenuPopupFrame, width_, visibleHeight_);
    painter.drawImage(MenuPopupFrame, MenuPopupFrame - scrollY_, client);
    painter.end();
    QPainter(this).drawImage(0, 0, window);
}

SalAccessibleNode QtMenuPopup::AccessibleSelf() const
{
    return AccessibleMenuPopup(opener_, {MenuPopupFrame, MenuPopupFrame, MenuPopupFrame + width_, MenuPopupFrame + visibleHeight_});
}

int QtMenuPopup::AccessibleChildCount() const
{
    return static_cast<int>(rows_.size());
}

bool QtMenuPopup::AccessibleDoDefaultAction(int index)
{
    if (index < 0 || index >= static_cast<int>(rows_.size()) || !Choosable(rows_[static_cast<size_t>(index)].spec))
        return false;
    QTimer::singleShot(0, this, [this, index] {
        if (submenu_ != nullptr && selected_ != index)
            submenu_->close();
        selected_ = index;
        selectedByMouse_ = false;
        submenuTimer_.stop();
        update();
        Key(Qt::Key_Return);
    });
    return true;
}

SalAccessibleNode QtMenuPopup::AccessibleChild(int index) const
{
    if (index < 0 || index >= static_cast<int>(rows_.size()))
        return SalAccessibleNode();
    const Row& row = rows_[static_cast<size_t>(index)];
    const int top = MenuPopupFrame + row.y - scrollY_;
    auto node = AccessiblePopupMenuItem(row.spec.text, row.spec.separator, row.spec.submenu, openAction_, executeAction_,
                                        {MenuPopupFrame, top, MenuPopupFrame + width_, top + row.height}, index == selected_,
                                        row.spec.unavailable, row.spec.checked, threeColumns_);
    node.state.offscreen = row.y + row.height <= scrollY_ || row.y >= scrollY_ + visibleHeight_;
    return node;
}
}
