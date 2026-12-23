// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtAboutDialog.h"
#include "QtDialogControls.h"
#include "common/SallyUrls.h"
#include "common/artwork/SplashPixels.h"
#include "common/ui/PngPixels.h"
#include "common/supporter/Supporter.rh"
#include "lang/lang.rh"
#include "texts.rh2"
#include "../mainwindow/QtSalSvg.h"
#include "../platform/QtDpiImage.h"
#include "../platform/QtThemeParts.h"

#include <QPainter>
#include <QScreen>
#include <QMouseEvent>
#include <QFile>

#include <algorithm>

namespace sally::qt
{
namespace
{
    constexpr std::uint32_t IdSupport = 62044, IdPlugins = 62045, IdSummary = 62043, IdLicense = IDC_STATIC_1 + 4;
    constexpr std::array<std::uint32_t, 3> Buttons{DialogIdOk, IdPlugins, IdSupport};

    QtMenuFontSpec IdentityFont(const wchar_t* face, int pixels, int weight = 400)
    {
        QtMenuFontSpec font{face, std::max(1, pixels), weight};
        font.grayscale = true;
        return font;
    }

    SalRgb RGBOf(std::uint32_t value)
    {
        return {static_cast<unsigned char>(value), static_cast<unsigned char>(value >> 8), static_cast<unsigned char>(value >> 16)};
    }

    QColor Ink(std::uint32_t value)
    {
        const auto c = RGBOf(value);
        return {c.R, c.G, c.B};
    }

    std::unique_ptr<QtControlPainter> IdentityPainter(const QtControlPainter& painter, const Sally::Artwork::IdentityStyle& style)
    {
        auto palette = painter.Colors();
        const auto colors = Sally::Artwork::Colors(style);
        palette.face = palette.window = RGBOf(colors.Paper);
        palette.windowText = RGBOf(colors.Muted);
        return std::make_unique<QtSallyControlPainter>(palette);
    }

    QByteArray Artwork(const char* resource)
    {
        QFile file(QString::fromLatin1(resource));
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
}

const SalLangDialog* QtAboutDialog::Template(const CLanguageCatalog& catalog)
{
    const auto* dialog = catalog.FindDialog(IDD_ABOUT);
    if (!dialog)
        return nullptr;
    const auto valid = [dialog](unsigned id, const wchar_t* cls, bool link = false)
    {
        const auto& items = dialog->Controls;
        const auto item = std::find_if(items.begin(), items.end(), [id](const auto& c)
                                       { return c.Id == id; });
        std::uint32_t style = 0;
        if (item == items.end() || item->Class != cls || !SalWindowStyleValue(item->Style, style))
            return false;
        if (item->Class == L"Button")
            return DialogKindOf(*item, style) == DialogControlKind::PushButton;
        return (style & 0x1f) != 3 && ((style & 0x10000) != 0) == link;
    };
    if (!valid(IDS_ABOUT_SALAMANDER, L"Static") || !valid(IdSummary, L"Static") || !valid(IdLicense, L"Static") ||
        !valid(IDC_ABOUT_WEBSITE, L"Static", true) || !valid(IDC_ABOUT_WWW, L"Static", true))
        return nullptr;
    for (auto id : Buttons)
        if (!valid(id, L"Button"))
            return nullptr;
    return dialog;
}

QtAboutDialog::QtAboutDialog(const CLanguageCatalog& catalog, const std::wstring& version, const QtAboutSupporter& supporter,
                             const Sally::Artwork::IdentityStyle& style, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner, {}, IdentityPainter(painter, style)), catalog_(catalog),
      style_(style), colors_(Sally::Artwork::Colors(style))
{
    setObjectName(QStringLiteral("aboutDialog"));
    for (auto id : {IDC_ABOUT_OPENSAL, IDC_ABOUT_LOGO, IDC_ABOUT_BOTTOM, IDC_STATIC_1, IDC_STATIC_1 + 2,
                    IDC_STATIC_1 + 3, IDC_STATIC_1 + 5})
        if (auto* placeholder = Control(id))
            placeholder->SetVisible(false);
    Control(IDS_ABOUT_SALAMANDER)->SetText(version);
    if (auto* site = dynamic_cast<QtDialogLink*>(Control(IDC_ABOUT_WEBSITE)))
    {
        site->SetText(String(IDS_IDENTITY_WEBSITE));
        site->SetAction([this] {
            if (openAddress)
                openAddress(Sally::Urls::Website);
        });
    }
    if (auto* repository = dynamic_cast<QtDialogLink*>(Control(IDC_ABOUT_WWW)))
    {
        repository->SetText(L"GitHub \u2197");
        repository->SetAction([this] {
            if (openAddress)
                openAddress(Sally::Urls::Repository);
        });
    }
    Refresh(supporter);
}

void QtAboutDialog::Refresh(const QtAboutSupporter& supporter)
{
    Control(IdSummary)->SetText(supporter.summary);
    Control(IdSupport)->SetText(String(IDS_SUP_SUPPORT));
    Control(IdPlugins)->SetText(String(IDS_MENU_HELP_ABOUTPLUGINS));
    LayoutIdentity();
    Repaint();
}

std::wstring QtAboutDialog::String(unsigned id) const
{
    const auto* text = catalog_.FindStringPointer(id);
    return text ? *text : std::wstring();
}

void QtAboutDialog::LayoutIdentity()
{
    using namespace Sally::Artwork;
    const auto work = screen()->availableGeometry().size() - QSize(32, 32);
    scale_ = std::min(720.0 / 880.0, std::max(1, work.width()) / AboutCanvasWidth);
    const auto px = [this](double n)
    { return std::max(1, qRound(n * scale_)); };
    AboutLayout layout{};
    int licenseHeight = 0, supportHeight = 0;
    for (int attempt = 0; attempt < 4; ++attempt)
    {
        body_ = std::make_unique<QtGdiText>(IdentityFont(TextFace(style_), px(15)));
        detail_ = std::make_unique<QtGdiText>(IdentityFont(TextFace(style_), px(13.2)));
        link_.reset();
        if (body_->MissingGlyphs(L"\u2197"))
        {
            auto symbols = std::make_unique<QtGdiText>(IdentityFont(L"Segoe UI Symbol", px(15)));
            if (symbols->IsValid() && !symbols->MissingGlyphs(L"\u2197"))
                link_ = std::move(symbols);
        }
        for (size_t i = 0; i < ControlCount(); ++i)
        {
            auto* control = ControlAtIndex(i);
            if (link_ && (control->Id() == IDC_ABOUT_WEBSITE || control->Id() == IDC_ABOUT_WWW))
                control->SetOwnFont(link_.get());
            else
                control->SetOwnFont(control->Id() == IdLicense || control->Id() == IdSummary ? detail_.get() : body_.get());
        }
        licenseHeight = static_cast<QtDialogStatic*>(Control(IdLicense))->WrapPlainText(px(431)).height();
        supportHeight = static_cast<QtDialogStatic*>(Control(IdSummary))->WrapPlainText(px(431)).height();
        const auto dpi = devicePixelRatioF();
        const double physicalScale = scale_ * dpi;
        QtGdiText physicalFont(IdentityFont(TextFace(style_), qRound(15 * physicalScale)));
        std::array<int, 3> captions{};
        for (size_t i = 0; i < Buttons.size(); ++i)
            captions[i] = physicalFont.PlainWidth(Control(Buttons[i])->Text());
        layout = MeasureAbout(physicalScale, qRound(AboutCanvasWidth * physicalScale), qRound(licenseHeight * dpi),
                              qRound(supportHeight * dpi), captions);
        layout.SupportTop = qRound(layout.SupportTop / dpi);
        layout.FooterHeight = qRound(layout.FooterHeight / dpi);
        layout.Height = qRound(layout.Height / dpi);
        for (auto& width : layout.ButtonWidths)
            width = qRound(width / dpi);
        if (layout.Height <= work.height() || attempt == 3)
            break;
        scale_ *= std::max(1, work.height()) / double(layout.Height);
    }
    footerHeight_ = layout.FooterHeight;
    SetClientSize(px(AboutCanvasWidth), layout.Height);
    const int version = std::min(px(431) - px(18), body_->PlainWidth(Control(IDS_ABOUT_SALAMANDER)->Text()));
    SetControlRect(IDS_ABOUT_SALAMANDER, {px(43), px(153), version, px(24)});
    SetControlRect(IDC_ABOUT_WEBSITE, {px(34), px(194), px(100), px(25)});
    SetControlRect(IDC_ABOUT_WWW, {px(152), px(194), px(135), px(25)});
    SetControlRect(IdLicense, {px(34), px(229), px(431), licenseHeight});
    SetControlRect(IdSummary, {px(34), layout.SupportTop, px(431), supportHeight});
    int right = ClientWidth() - px(22);
    for (size_t i = 0; i < Buttons.size(); ++i)
    {
        right -= layout.ButtonWidths[i];
        SetControlRect(Buttons[i], {right, layout.Height - footerHeight_ + px(16), layout.ButtonWidths[i], px(36)});
        right -= px(10);
    }
    canvas_ = {};
}

void QtAboutDialog::PaintBackground(QImage& client) const
{
    if (canvas_.size() != client.size() || canvas_.devicePixelRatio() != client.devicePixelRatio())
    {
        DrawCanvas(client);
        canvas_ = client;
    }
    else
        client = canvas_;
}

void QtAboutDialog::DrawCanvas(QImage& client) const
{
    using namespace Sally::Artwork;
    const double scale = ClientWidth() / AboutCanvasWidth;
    const auto px = [scale](double n)
    { return qRound(scale * n); };
    const auto dpr = client.devicePixelRatio();
    const int band = ClientHeight() - footerHeight_;
    client.fill(Ink(colors_.Paper));
    const int solid = qRound(px(440) * dpr);
    const int span = client.width() - solid;
    const auto start = RGBOf(colors_.Band), end = RGBOf(colors_.BandLight);
    for (int y = qRound(band * dpr); y < client.height(); ++y)
    {
        auto* row = reinterpret_cast<QRgb*>(client.scanLine(y));
        std::fill_n(row, solid, qRgb(start.R, start.G, start.B));
        for (int x = 0; x < span; ++x)
        {
            const auto channel = [=](int a, int b)
            { return (a * (span - x) + b * x) / span; };
            row[solid + x] = qRgb(channel(start.R, end.R), channel(start.G, end.G), channel(start.B, end.B));
        }
    }
    const auto placement = ArtPlacement(client.width(), true);
    const Sally::Artwork::Rect art{placement.Left, placement.Top, client.width(), placement.Top + placement.Side};
    const auto svg = Artwork(":/sally/identity-gecko");
    std::vector<unsigned char> png, pixels;
    int sw = 0, sh = 0;
    std::vector<std::uint32_t> mascot;
    if (EmbeddedPng(std::string_view(svg.constData(), svg.size()), png) &&
        DecodePngPixels(png.data(), png.size(), PngGetAlpha | PngPremultiply, sw, sh, mascot))
        pixels = MascotOverlay(reinterpret_cast<const unsigned char*>(mascot.data()), sw, sh, client.width(), client.height(), &art);
    if (!pixels.empty())
    {
        QImage layer(pixels.data(), client.width(), client.height(), QImage::Format_ARGB32_Premultiplied);
        layer.setDevicePixelRatio(dpr);
        QtSalSvg::Blend(client, 0, 0, layer);
    }
    else
    {
        auto hand = QtSalSvg::RasterizeFit(Artwork(":/sally/about-hand"), placement.Side, -1);
        hand.setDevicePixelRatio(dpr);
        QtSalSvg::Blend(client, qRound(placement.Left / dpr), px(16), hand);
    }
    if (!style_.Lettering)
    {
        const auto full = QtSalSvg::RasterizeFit(Artwork(":/sally/about-name"), WordmarkRasterWidth(qRound(205.4 * scale * dpr)), -1);
        const auto [x, y, width, height] = WordmarkCrop(full.width());
        auto mark = full.copy(x, y, width, height);
        const auto brand = Ink(colors_.Brand);
        for (int row = 0; row < mark.height(); ++row)
        {
            auto* p = mark.scanLine(row);
            for (int col = 0; col < mark.width(); ++col, p += 4)
            {
                p[0] = static_cast<uchar>((brand.blue() * p[3] + 127) / 255);
                p[1] = static_cast<uchar>((brand.green() * p[3] + 127) / 255);
                p[2] = static_cast<uchar>((brand.red() * p[3] + 127) / 255);
            }
        }
        mark.setDevicePixelRatio(dpr);
        QtSalSvg::Blend(client, px(33.7), px(16), mark);
    }
    else
        QtGdiText(IdentityFont(LetterFace(style_), px(84.48), style_.Lettering == 5 ? 400 : 700)).DrawPlain(client, px(33.7), px(16), L"Sally", Ink(colors_.Brand));
    const auto tagline = String(IDS_SPLASH_TAGLINE);
    for (int size = std::max(1, px(21.56)); size > 0; --size)
    {
        QtGdiText font(IdentityFont(TextFace(style_), size));
        if (font.PlainWidth(tagline) > px(475) - px(33.7) && size > 1)
            continue;
        font.DrawPlain(client, px(33.7), px(108) + (px(138.5) - px(108) - font.Metrics().height) / 2, tagline, Ink(colors_.Muted));
        break;
    }
    QtGdiText credits(IdentityFont(TextFace(style_), px(12)));
    const std::wstring copyright = IdentityCopyright;
    const auto split = copyright.find(L'\n');
    const int top = ClientHeight() - px(47.5);
    credits.DrawPlain(client, px(33.7), top, copyright.substr(0, split), Ink(colors_.Credit));
    credits.DrawPlain(client, px(33.7), top + credits.Metrics().height, copyright.substr(split + 1), Ink(colors_.Credit));
    QPainter painter(&client);
    painter.setPen(Qt::NoPen);
    const QRectF pill(px(34), px(149), Control(IDS_ABOUT_SALAMANDER)->Rect().width() + px(18), px(180) - px(149));
    const auto radius = px(6) / 2.;
    painter.setBrush(Ink(colors_.Line));
    painter.drawRoundedRect(pill, radius, radius);
    painter.setBrush(Ink(colors_.Wash));
    painter.drawRoundedRect(pill.adjusted(1, 1, -1, -1), std::max(0., radius - 1), std::max(0., radius - 1));
    painter.fillRect(px(34), Control(IdSummary)->Rect().top() - px(14), px(465) - px(34), 1, Ink(colors_.Line));
}

bool QtAboutDialog::ButtonBrush(SalRgb& color) const
{
    color = RGBOf(colors_.Band);
    return true;
}

bool QtAboutDialog::PaintsControl(size_t index, QImage& client)
{
    const auto* control = ControlAtIndex(index);
    const auto id = control->Id();
    const auto rect = control->Rect();
    const bool focused = HasKeyboard() && FocusIndex() == static_cast<int>(index);
    if (id == IDS_ABOUT_SALAMANDER)
        body_->DrawPlain(client, rect.left(), rect.top(), control->Text(), Ink(colors_.Brand));
    else if (id == DialogIdOk)
    {
        QPainter(&client).fillRect(rect, Ink(colors_.Brand));
        body_->DrawPlain(client, rect.left() + (rect.width() - body_->PlainWidth(control->Text())) / 2,
                         rect.top() + (rect.height() - body_->Metrics().height) / 2, control->Text(), Qt::white);
        if (focused)
            Painter().FocusRect(client, rect.adjusted(3, 3, -3, -3), rect.topLeft());
    }
    else if (id == IDC_ABOUT_WEBSITE || id == IDC_ABOUT_WWW)
    {
        const auto color = Ink(colors_.Link);
        const auto& font = link_ ? *link_ : *body_;
        const int width = std::min(rect.width(), font.PlainWidth(control->Text()));
        auto clipped = CopyLogicalRect(client, rect);
        font.DrawPlain(clipped, 0, 0, control->Text(), color);
        QPainter(&clipped).fillRect(0, font.Metrics().ascent, width, 1, color);
        QPainter(&client).drawImage(rect.topLeft(), clipped);
        if (focused)
            Painter().FocusRect(client, QRect(rect.topLeft(), QSize(width + 1, font.Metrics().height)).intersected(rect), rect.topLeft());
    }
    else
        return false;
    return true;
}

bool QtAboutDialog::OnBackground(const QPoint& p) const
{
    for (size_t i = 0; i < ControlCount(); i++)
    {
        const QtDialogControl* control = ControlAtIndex(i);
        if (control->Visible() && control->Enabled() && (control->Style() & 0x00010000) != 0 && control->Rect().contains(p))
            return false;
    }
    return true;
}

void QtAboutDialog::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton && OnBackground(event->position().toPoint()))
    {
        dragging_ = true;
        QPoint origin = geometry().topLeft();
        int x = 0, y = 0;
        if (QtBorderedClientOrigin(static_cast<std::uintptr_t>(winId()), x, y))
            origin = QPoint(qRound(x / devicePixelRatioF()), qRound(y / devicePixelRatioF()));
        dragFrom_ = event->globalPosition().toPoint() - origin;
        return;
    }
    QtDialogHost::mousePressEvent(event);
}

void QtAboutDialog::mouseMoveEvent(QMouseEvent* event)
{
    if (dragging_)
    {
        const QPoint target = event->globalPosition().toPoint() - dragFrom_;
        const qreal dpr = devicePixelRatioF();
        if (QtMoveBorderedClientWindow(static_cast<std::uintptr_t>(winId()), qRound(target.x() * dpr),
                                       qRound(target.y() * dpr)))
            return;
        move(target);
        return;
    }
    QtDialogHost::mouseMoveEvent(event);
}

void QtAboutDialog::mouseReleaseEvent(QMouseEvent* event)
{
    if (dragging_ && event->button() == Qt::LeftButton)
    {
        dragging_ = false;
        return;
    }
    QtDialogHost::mouseReleaseEvent(event);
}

void QtAboutDialog::Command(std::uint32_t id)
{
    if (id == IdSupport)
    {
        if (supportSally)
            supportSally();
        return;
    }
    if (id == IdPlugins)
    {
        if (aboutPlugin)
        {
            const auto button = Control(IdPlugins)->Rect();
            aboutPlugin(QRect(mapToGlobal(button.topLeft()), button.size()));
        }
        return;
    }
    QtDialogHost::Command(id);
}
}
