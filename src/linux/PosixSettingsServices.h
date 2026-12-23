// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../common/IEnvironment.h"
#include "../common/IExecutableLocator.h"
#include "../common/IRegistry.h"

#include <memory>
#include <functional>
#include <string>

std::string SalDefaultRegistryStorePath();
IRegistry* GetPosixRegistry();
std::unique_ptr<IRegistry> CreatePosixRegistry(const std::string& storePath);
bool PosixRegistryFileParses(const std::string& path);
RegistryResult FlushPosixRegistry(IRegistry* registry);
RegistryResult UpdatePosixRegistry(IRegistry& registry, const std::function<RegistryResult(IRegistry&)>& edit);
RegistryResult EditPosixRegistrySnapshot(IRegistry& registry, const std::function<RegistryResult(IRegistry&)>& edit);
RegistryResult InspectPosixRegistry(IRegistry& registry, const std::function<RegistryResult(IRegistry&)>& read);

IEnvironment* GetPosixEnvironment();

IExecutableLocator* GetPosixExecutableLocator();
