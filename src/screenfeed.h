#pragma once

#include <QElapsedTimer>
#include <QRectF>
#include <QVector>

#include "effects.h"

// The screen, shrunk to a few dozen colors across: what the Screen glow
// effect reads. Each LED looks up a spot in it, so all the work on the full
// picture happens once per captured frame, never once per LED.
struct ScreenGrid {
    static constexpr int Width = 64;
    static constexpr int Height = 36;

    int width = 0, height = 0;
    QVector<Rgb> colors; // row by row

    bool isEmpty() const { return colors.isEmpty(); }
    // The color at (u, v), each 0 to 1 across the picture, blended between
    // the four nearest cells.
    Rgb at(float u, float v) const;

    // The byte order of a captured frame's pixels, four bytes each.
    enum Order { Bgrx, Rgbx };
    // Averages the frame into a Width x Height grid. A frame is millions of
    // pixels, so each cell reads at most an 8 x 8 spread of its own.
    static ScreenGrid shrink(const uchar *pixels, int width, int height, int stride, Order order);
};

// The latest grid and where the monitor sits on the canvas. One feed for the
// whole app, filled by the screen capture and read by every Screen glow
// effect: the LEDs, the canvas preview and the gallery's thumbnail. It is
// only touched from the GUI thread.
class ScreenFeed {
public:
    static ScreenFeed &instance();

    // The frame on the canvas, in effect units (0 to Effects::Aspect across,
    // 0 to 1 down).
    QRectF frame() const { return m_frame; }
    void setFrame(const QRectF &frame) { m_frame = frame; }

    // How long a change on screen takes to come through, in milliseconds,
    // so a cut in a film doesn't flash the room.
    void setSmoothing(int ms) { m_smoothing = ms; }
    // A new captured grid, eased into the last one.
    void push(const ScreenGrid &grid);
    // No live picture any more: the effect falls back to its stand-in.
    void clear();
    // The grid to draw, or nullptr when nothing is captured.
    const ScreenGrid *live() const { return m_grid.isEmpty() ? nullptr : &m_grid; }

private:
    QRectF m_frame{(1.6 - 0.56) / 2, (1 - 0.315) / 2, 0.56, 0.315};
    int m_smoothing = 150;
    ScreenGrid m_grid;
    QElapsedTimer m_lastPush;
};
