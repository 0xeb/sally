// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cstdlib>
#include <functional>
#include <vector>

struct GdiPoint
{
    int x = 0, y = 0;
};

inline void GdiLinePixels(GdiPoint from, GdiPoint to, const std::function<void(int x, int y)>& plot)
{
    const int dx = to.x - from.x, dy = to.y - from.y;
    const int adx = std::abs(dx), ady = std::abs(dy);
    int octant;
    if (dy > 0)
        octant = dx > 0 ? (dx > dy ? 1 : 2) : (-dx > dy ? 4 : 3);
    else
        octant = dx < 0 ? (-dx > -dy ? 5 : 6) : (dx > -dy ? 8 : 7);
    const int bias = ((1 << (octant - 1)) & 0xb4) != 0 ? 1 : 0;
    const bool xMajor = octant == 1 || octant == 4 || octant == 5 || octant == 8;
    const int xInc = (octant == 1 || octant == 2 || octant == 7 || octant == 8) ? 1 : -1;
    const int yInc = (octant == 1 || octant == 2 || octant == 3 || octant == 4) ? 1 : -1;
    int x = from.x, y = from.y;
    if (xMajor)
    {
        int err = 2 * ady - adx;
        const int add1 = 2 * ady - 2 * adx, add2 = 2 * ady;
        for (int len = adx; len > 0; len--)
        {
            plot(x, y);
            if (err + bias > 0)
            {
                y += yInc;
                err += add1;
            }
            else
                err += add2;
            x += xInc;
        }
    }
    else
    {
        int err = 2 * adx - ady;
        const int add1 = 2 * adx - 2 * ady, add2 = 2 * adx;
        for (int len = ady; len > 0; len--)
        {
            plot(x, y);
            if (err + bias > 0)
            {
                x += xInc;
                err += add1;
            }
            else
                err += add2;
            y += yInc;
        }
    }
}

inline void GdiPolygonPixels(const std::vector<GdiPoint>& points, const std::function<void(int x, int y)>& plot)
{
    const size_t n = points.size();
    if (n < 2)
        return;
    struct Edge
    {
        int ymin, ymax;
        int x, d, m, m1, incr1, incr2;
    };
    std::vector<Edge> edges;
    int top = points[0].y, bottom = points[0].y;
    for (size_t i = 0; i < n; i++)
    {
        GdiPoint a = points[i], b = points[(i + 1) % n];
        top = (std::min)(top, a.y);
        bottom = (std::max)(bottom, a.y);
        if (a.y == b.y)
            continue;
        if (a.y > b.y)
            std::swap(a, b);
        Edge e{};
        e.ymin = a.y;
        e.ymax = b.y;
        const int dy = b.y - a.y;
        e.x = a.x;
        const int dx = b.x - a.x;
        e.m = dx / dy;
        if (dx < 0)
        {
            e.m1 = e.m - 1;
            e.incr1 = -2 * dx + 2 * dy * e.m1;
            e.incr2 = -2 * dx + 2 * dy * e.m;
            e.d = 2 * e.m * dy - 2 * dx - 2 * dy;
        }
        else
        {
            e.m1 = e.m + 1;
            e.incr1 = 2 * dx - 2 * dy * e.m1;
            e.incr2 = 2 * dx - 2 * dy * e.m;
            e.d = -2 * e.m * dy + 2 * dx;
        }
        edges.push_back(e);
    }
    for (int y = top; y < bottom; y++)
    {
        std::vector<int> crossings;
        for (Edge& e : edges)
        {
            if (y < e.ymin || y >= e.ymax)
                continue;
            crossings.push_back(e.x);
            if (e.m1 > 0)
            {
                if (e.d > 0)
                {
                    e.x += e.m1;
                    e.d += e.incr1;
                }
                else
                {
                    e.x += e.m;
                    e.d += e.incr2;
                }
            }
            else
            {
                if (e.d >= 0)
                {
                    e.x += e.m1;
                    e.d += e.incr1;
                }
                else
                {
                    e.x += e.m;
                    e.d += e.incr2;
                }
            }
        }
        std::sort(crossings.begin(), crossings.end());
        for (size_t i = 0; i + 1 < crossings.size(); i += 2)
            for (int x = crossings[i]; x < crossings[i + 1]; x++)
                plot(x, y);
    }
    for (size_t i = 0; i < n; i++)
        GdiLinePixels(points[i], points[(i + 1) % n], plot);
}

inline void GdiDottedRectanglePixels(int left, int top, int right, int bottom,
                                     const std::function<void(int x, int y, bool dash)>& plot)
{
    if (right - left < 1 || bottom - top < 1)
        return;
    const GdiPoint corners[4] = {{right - 1, top}, {left, top}, {left, bottom - 1}, {right - 1, bottom - 1}};
    int phase = 0;
    for (int i = 0; i < 4; i++)
    {
        const GdiPoint from = corners[i], to = corners[(i + 1) % 4];
        const int dx = (to.x > from.x) - (to.x < from.x), dy = (to.y > from.y) - (to.y < from.y);
        const int steps = std::max(std::abs(to.x - from.x), std::abs(to.y - from.y));
        for (int k = 0; k < steps; k++, phase++)
            plot(from.x + dx * k, from.y + dy * k, phase % 6 < 3);
    }
}
