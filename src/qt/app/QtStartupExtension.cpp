// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtStartupExtension.h"

namespace sally::qt
{
namespace
{
std::vector<QtStartupExtension*>& Registry()
{
    static std::vector<QtStartupExtension*> extensions;
    return extensions;
}
}

void RegisterQtStartupExtension(QtStartupExtension& extension)
{
    Registry().push_back(&extension);
}

const std::vector<QtStartupExtension*>& QtStartupExtensions()
{
    return Registry();
}
}
