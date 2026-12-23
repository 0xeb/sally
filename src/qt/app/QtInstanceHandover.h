// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/CommandLineParser.h"
#include "common/IRegistry.h"

#include <functional>
#include <memory>

class QWidget;

namespace sally::qt
{
class QtInstanceHandover
{
public:
    using Take = std::function<bool(const sally::cmdline::CommandLineRequest& request)>;

    virtual ~QtInstanceHandover() = default;
    virtual RegistryResult BeginStartup() = 0;
    virtual void EndStartup() = 0;

    virtual bool HandOver(const sally::cmdline::CommandLineRequest& request, int waitMs) = 0;

    virtual bool Listen(Take take) = 0;
    virtual bool PublishRoot(QWidget&) { return true; }
};

std::unique_ptr<QtInstanceHandover> MakeInstanceHandover(const std::wstring& profile, const std::string& settings);
}
