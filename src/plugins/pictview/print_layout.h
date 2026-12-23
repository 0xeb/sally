// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <string>

namespace pictview
{

enum class PrintUnits
{
    Inches,
    Centimeters,
    Millimeters,
    Points,
    Picas,
};

double PointsToUnits(double points, PrintUnits units);
double UnitsToPoints(double value, PrintUnits units);

std::wstring FormatPrintNumber(double value, int decimals = 4);
bool ParsePrintNumber(const std::wstring& text, double& value);

struct PrintSettings
{
    bool Center = true;
    bool Fit = true;
    bool KeepAspect = true;
    bool BoundingBox = false;
    bool Selection = false;
    double Left = 0;
    double Top = 0;
    double Width = 0;
    double Height = 0;
    double Scale = 100;
    PrintUnits Units = PrintUnits::Millimeters;
};

struct PrinterPage
{
    double PaperWidth = 0;
    double PaperHeight = 0;
    double MarginLeft = 0;
    double MarginTop = 0;
    double MarginRight = 0;
    double MarginBottom = 0;
    int DpiX = 0;
    int DpiY = 0;
    int PrintableWidth = 0;
    int PrintableHeight = 0;

    bool Valid() const;
};

PrinterPage DescribePrinterPage(HDC printer);

void NaturalPrintSize(unsigned width, unsigned height, double imageDpiX, double imageDpiY, int fallbackDpiX,
                      int fallbackDpiY, double& widthPoints, double& heightPoints);

struct PrintPlacement
{
    bool Valid = false;
    double Left = 0;
    double Top = 0;
    double Width = 0;
    double Height = 0;
};
PrintPlacement PlaceOnPage(const PrintSettings& settings, double imageWidthPoints, double imageHeightPoints,
                           double printableWidthPoints, double printableHeightPoints);

RECT PlacementToDevice(const PrintPlacement& placement, const PrinterPage& page);

}
