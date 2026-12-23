// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalModuleResources.h"
#include "spl_vers.h"

#define SAL_DEFINE_CORE_MODULE_VERSION()                                                  \
    SAL_DEFINE_MODULE_VERSION(VERSINFO_SALAMANDER_MAJOR, VERSINFO_SALAMANDER_MINORA,      \
                              VERSINFO_SALAMANDER_MINORB, VERSINFO_BUILDNUMBER,           \
                              VERSINFO_SALAMANDER_VERSION_W)

#define SAL_PLUGIN_VERSION_TEXT_W L"" VERSINFO_VERSION

#define SAL_DEFINE_PLUGIN_MODULE_VERSION()                                                \
    SAL_DEFINE_MODULE_VERSION(VERSINFO_MAJOR, VERSINFO_MINORA, VERSINFO_MINORB,           \
                              VERSINFO_BUILDNUMBER, SAL_PLUGIN_VERSION_TEXT_W)
