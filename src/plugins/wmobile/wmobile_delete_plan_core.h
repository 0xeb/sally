// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>

namespace wmobile
{

struct DeleteCandidate
{
    int block = 0;
    bool isDirectory = false;
};

bool StartsNonEmptyDirectoryBlock(const DeleteCandidate* items,
                                  size_t count,
                                  size_t index,
                                  int previousBlock);

size_t LastIndexOfBlock(const DeleteCandidate* items, size_t count, size_t index);

}
