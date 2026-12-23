// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/artwork/IdentityStyle.h"

#include <functional>
#include <memory>
#include <string>

namespace sally::qt
{
struct QtAboutSupporter
{
    std::wstring summary;
    bool offerSupport = true;
};

class QtAboutDialog final : public QtDialogHost
{
public:
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    QtAboutDialog(const CLanguageCatalog& catalog, const std::wstring& version, const QtAboutSupporter& supporter,
                  const Sally::Artwork::IdentityStyle& style, const QtControlPainter& painter, QWidget* owner);

    std::function<void()> supportSally;
    std::function<void(const QRect& anchor)> aboutPlugin;
    std::function<void(const std::wstring& url)> openAddress;

    void Command(std::uint32_t id) override;
    void Refresh(const QtAboutSupporter& supporter);

protected:
    void PaintBackground(QImage& client) const override;
    bool ButtonBrush(SalRgb& color) const override;
    bool PaintsControl(size_t index, QImage& client) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    void LayoutIdentity();
    void DrawCanvas(QImage& client) const;
    bool OnBackground(const QPoint& p) const;
    std::wstring String(unsigned id) const;

    const CLanguageCatalog& catalog_;
    Sally::Artwork::IdentityStyle style_;
    Sally::Artwork::IdentityColors colors_;
    std::unique_ptr<QtGdiText> body_, detail_, link_;
    double scale_ = 1;
    int footerHeight_ = 0;
    mutable QImage canvas_;
    bool dragging_ = false;
    QPoint dragFrom_;
};
}
