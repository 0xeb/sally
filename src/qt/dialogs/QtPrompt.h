// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/PromptRequest.h"

#include <functional>

class CLanguageCatalog;
class QWidget;

namespace sally::qt
{
void QtPresentPrompt(const PromptRequest& request, const CLanguageCatalog& catalog, const QtControlPainter& painter,
                     QWidget* owner, std::function<void(int command, bool checked)> answered = {});
}
