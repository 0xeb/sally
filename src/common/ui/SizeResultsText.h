// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The texts of Calculate Occupied Space's results (CSizeResultsDlg, IDD_SIZERESULTS), toolkit-neutral:
// the percentages as the dialog prints them ("%-1.4lg %%", the point the locale's decimal separator),
// the utilization, the compress ratio and the estimate for a cluster size.

#include <cstdint>
#include <cwchar>
#include <string>
#include <vector>

// FormatStrW(format, value) and PointToLocalDecimalSeparator: the last point the separator
inline std::wstring SizeResultsPercentText(const wchar_t* format, double value, const std::wstring& decimal)
{
    wchar_t buffer[64];
    std::swprintf(buffer, sizeof(buffer) / sizeof(buffer[0]), format, value);
    std::wstring text = buffer;
    const std::wstring::size_type point = text.find_last_of(L'.');
    if (point != std::wstring::npos)
        text.replace(point, 1, decimal);
    return text;
}

// Disk space utilization: the size against the occupied space; above 1000 % fixed with two decimals
// (a sparse file's 3051757.83 %, not 3.052e+006 %)
inline std::wstring SizeResultsUtilizationText(std::uint64_t size, std::uint64_t occupied, const std::wstring& decimal)
{
    if (occupied == 0)
        return L"0 %";
    const double result = 100 * static_cast<double>(size) / static_cast<double>(occupied);
    return SizeResultsPercentText(result > 1000 ? L"%-1.2lf %%" : L"%-1.4lg %%", result, decimal);
}

// Compress ratio: the compressed size against the size
inline std::wstring SizeResultsCompressRatioText(std::uint64_t size, std::uint64_t compressed, const std::wstring& decimal)
{
    if (size == 0)
        return L"100 %";
    return SizeResultsPercentText(L"%-1.4lg %%", 100 * static_cast<double>(compressed) / static_cast<double>(size), decimal);
}

// UpdateEstimate: each non-empty file taken up to whole clusters of the typed size
inline std::uint64_t SizeResultsEstimated(const std::vector<std::uint64_t>& sizes, std::uint64_t bytesPerCluster)
{
    std::uint64_t estimated = 0;
    for (std::uint64_t s : sizes)
    {
        if (s == 0)
            continue;
        estimated += s - ((s - 1) % bytesPerCluster) + (bytesPerCluster - 1);
    }
    return estimated;
}

// Cluster utilization: the size against the estimate
inline std::wstring SizeResultsEstimateUtilizationText(std::uint64_t size, std::uint64_t estimated, const std::wstring& decimal)
{
    if (estimated == 0)
        return L"0 %";
    return SizeResultsPercentText(L"%-1.4lg %%", 100 * static_cast<double>(size) / static_cast<double>(estimated), decimal);
}

// the cluster sizes the combo box offers
inline const std::vector<std::uint32_t>& SizeResultsClusterSizes()
{
    static const std::vector<std::uint32_t> sizes = {512, 1024, 2048, 4096, 8192, 16384, 32768, 65536, 131072, 262144};
    return sizes;
}
