// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <initializer_list>

namespace sally::ui
{
    struct MarkerPoint
    {
        int x, y;
    };

    template <class Ellipse, class Rect, class Line, class Arc, class Number>
    void DrawMarker(unsigned marker, Ellipse circle, Rect rect, Line line, Arc arc, Number number)
    {
        switch (marker)
        {
        case 1:
            circle(3, 3, 17, 17);
            break;
        case 2:
            rect(4, 4, 16, 16);
            break;
        case 3:
            line({{10, 3}, {18, 17}, {2, 17}}, true);
            break;
        case 4:
            line({{10, 2}, {18, 10}, {10, 18}, {2, 10}}, true);
            break;
        case 5:
            line({{6, 3}, {14, 3}, {18, 10}, {14, 17}, {6, 17}, {2, 10}}, true);
            break;
        case 6:
            line({{10, 2}, {18, 8}, {15, 18}, {5, 18}, {2, 8}}, true);
            break;
        case 7:
            line({{6, 2}, {14, 2}, {18, 6}, {18, 14}, {14, 18}, {6, 18}, {2, 14}, {2, 6}}, true);
            break;
        case 8:
            line({{4, 4}, {16, 16}});
            line({{16, 4}, {4, 16}});
            break;
        case 9:
            line({{10, 2}, {10, 18}});
            line({{2, 10}, {18, 10}});
            break;
        case 10:
            line({{10, 2}, {12, 7}, {18, 8}, {14, 12}, {15, 18}, {10, 15}, {5, 18}, {6, 12}, {2, 8}, {8, 7}}, true);
            break;
        case 11:
            circle(3, 3, 17, 17);
            circle(7, 7, 13, 13);
            break;
        case 12:
            circle(4, 4, 16, 16);
            line({{10, 1}, {10, 6}});
            line({{10, 14}, {10, 19}});
            line({{1, 10}, {6, 10}});
            line({{14, 10}, {19, 10}});
            break;
        case 13:
            for (int at : {4, 10, 16})
                line({{at, 4}, {at, 16}});
            break;
        case 14:
            line({{4, 17}, {16, 3}});
            break;
        case 15:
            line({{3, 4}, {10, 16}, {17, 4}});
            break;
        case 16:
            arc(3, 3, 17, 17, 10, 17, 10, 3);
            line({{10, 3}, {10, 17}});
            break;
        case 17:
            rect(3, 3, 17, 17);
            line({{10, 3}, {10, 17}});
            line({{3, 10}, {17, 10}});
            break;
        case 18:
            arc(4, 3, 16, 15, 16, 9, 4, 9);
            line({{4, 9}, {4, 16}});
            line({{16, 9}, {16, 16}});
            break;
        case 19:
            line({{4, 3}, {16, 3}, {4, 17}, {16, 17}}, true);
            break;
        case 20:
            line({{2, 10}, {18, 10}});
            line({{11, 3}, {18, 10}, {11, 17}});
            break;
        case 21:
            line({{7, 3}, {3, 3}, {3, 17}, {7, 17}});
            line({{13, 3}, {17, 3}, {17, 17}, {13, 17}});
            break;
        case 22:
            line({{10, 2}, {17, 8}, {10, 18}, {3, 8}}, true);
            break;
        case 23:
            line({{6, 4}, {11, 10}, {6, 16}, {1, 10}}, true);
            line({{14, 4}, {19, 10}, {14, 16}, {9, 10}}, true);
            break;
        case 24:
            circle(2, 6, 10, 14);
            circle(10, 6, 18, 14);
            break;
        default:
            if (marker >= 25 && marker <= 32)
            {
                circle(1, 1, 19, 19);
                number(marker);
            }
            break;
        }
    }
}
