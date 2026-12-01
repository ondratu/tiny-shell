#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

// The contrast ratio of two 0xRRGGBB colors by WCAG 2.x (1 to 21)
inline double luminance(uint32_t color)
{
    double sum = 0;
    const double weight[] = {0.2126, 0.7152, 0.0722};
    for (int i = 0; i < 3; ++i) {
        const double c = ((color >> (16 - 8 * i)) & 0xFFU) / 255.0;
        sum += weight[i] *
               (c <= 0.03928 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
    }
    return sum;
}

inline double contrast(uint32_t a, uint32_t b)
{
    const double x = luminance(a);
    const double y = luminance(b);
    return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}
