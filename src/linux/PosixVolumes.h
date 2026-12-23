// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../common/IVolumes.h"

#include <functional>
#include <string>
#include <vector>

std::vector<VolumeEntry> SalVolumesFromMountInfo(const std::string& mountInfo, const std::string& home,
                                                 const std::function<bool(unsigned major, unsigned minor)>& removable);

bool SalTreeMountIsLocal(const std::string& path);
