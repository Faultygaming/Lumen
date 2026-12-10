#include "screenfeed.h"

#include <algorithm>
#include <cmath>

Rgb ScreenGrid::at(float u, float v) const {
    if (colors.isEmpty())
        return {};
    // Cell centers sit at (i + 0.5) / size, so blend between those.
    const float fx = std::clamp(u, 0.f, 1.f) * width - 0.5f;
    const float fy = std::clamp(v, 0.f, 1.f) * height - 0.5f;
    const int x0 = std::clamp(int(std::floor(fx)), 0, width - 1), y0 = std::clamp(int(std::floor(fy)), 0, height - 1);
    const int x1 = std::min(x0 + 1, width - 1), y1 = std::min(y0 + 1, height - 1);
    const float kx = std::clamp(fx - float(x0), 0.f, 1.f), ky = std::clamp(fy - float(y0), 0.f, 1.f);
    const auto lerp = [](const Rgb &a, const Rgb &b, float k) {
        return Rgb{a.r + (b.r - a.r) * k, a.g + (b.g - a.g) * k, a.b + (b.b - a.b) * k};
    };
    const Rgb top = lerp(colors[y0 * width + x0], colors[y0 * width + x1], kx);
    const Rgb bottom = lerp(colors[y1 * width + x0], colors[y1 * width + x1], kx);
    return lerp(top, bottom, ky);
}

ScreenGrid ScreenGrid::shrink(const uchar *pixels, int width, int height, int stride, Order order) {
    ScreenGrid grid;
    if (!pixels || width <= 0 || height <= 0 || stride < width * 4)
        return grid;
    grid.width = std::min(Width, width);
    grid.height = std::min(Height, height);
    grid.colors.resize(grid.width * grid.height);
    const int red = order == Bgrx ? 2 : 0, blue = order == Bgrx ? 0 : 2;
    for (int gy = 0; gy < grid.height; ++gy) {
        const int top = gy * height / grid.height, bottom = (gy + 1) * height / grid.height;
        const int stepY = std::max(1, (bottom - top) / 8);
        for (int gx = 0; gx < grid.width; ++gx) {
            const int left = gx * width / grid.width, right = (gx + 1) * width / grid.width;
            const int stepX = std::max(1, (right - left) / 8);
            quint32 r = 0, g = 0, b = 0, n = 0;
            for (int y = top + stepY / 2; y < bottom; y += stepY) {
                const uchar *line = pixels + qsizetype(y) * stride;
                for (int x = left + stepX / 2; x < right; x += stepX) {
                    const uchar *p = line + x * 4;
                    r += p[red];
                    g += p[1];
                    b += p[blue];
                    ++n;
                }
            }
            const float scale = n ? 1.f / (255.f * float(n)) : 0.f;
            grid.colors[gy * grid.width + gx] = {float(r) * scale, float(g) * scale, float(b) * scale};
        }
    }
    return grid;
}

ScreenFeed &ScreenFeed::instance() {
    static ScreenFeed feed;
    return feed;
}

void ScreenFeed::push(const ScreenGrid &grid) {
    if (grid.isEmpty())
        return;
    // A new size (another monitor, a mode change) starts over rather than
    // blending cells that don't line up.
    if (m_grid.width != grid.width || m_grid.height != grid.height || !m_lastPush.isValid()) {
        m_grid = grid;
        m_lastPush.start();
        return;
    }
    const float dt = float(m_lastPush.restart());
    // Eases toward the new picture: after m_smoothing ms, about two thirds of
    // the way there, the same however often frames arrive.
    const float k = m_smoothing <= 0 ? 1.f : 1.f - std::exp(-dt / float(m_smoothing));
    for (int i = 0; i < m_grid.colors.size(); ++i) {
        Rgb &c = m_grid.colors[i];
        const Rgb &n = grid.colors[i];
        c = {c.r + (n.r - c.r) * k, c.g + (n.g - c.g) * k, c.b + (n.b - c.b) * k};
    }
}

void ScreenFeed::clear() {
    m_grid = {};
    m_lastPush.invalidate();
}
