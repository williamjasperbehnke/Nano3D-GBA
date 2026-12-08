#pragma once

#include <cstdint>

namespace nano::draw {

struct Rect { int x, y, w, h; };
struct Point { int x, y; };
struct EdgeGuide { Point from, to; const bool* incidentFaces; };

constexpr int Width = 240, Height = 160;
constexpr Rect Screen{0,0,Width,Height};

enum Ink : uint8_t {
    Back, View, Panel, PanelRaised, Border, Text, Muted, Dim, Orange, OrangeDark,
    AxisX, AxisY, AxisZ, Grid, GridMajor, Black, White, Steel, Shadow, Gold, GridUnder, GridUnderMajor,
    Material = 32, SelectedMask = 128
};

void init();
void begin();
void cacheBase();
int cacheBytes();
void present();
void bounds(Rect rect);
void pixel(int x, int y, int color);
void box(int x, int y, int w, int h, int color);
void frame(int x, int y, int w, int h, int color);
void line(int x0, int y0, int x1, int y1, int color);
bool clipLine(int& x0, int& y0, int& x1, int& y1, Rect rect);
int depthRows(int width, bool faceGuides);
void beginDepth(Rect area, bool faceGuides);
void triangle(const Point (&points)[3], const uint16_t (&depths)[3], int color, int faceId = 0);
void faceGuides(Rect viewport, Rect activeBounds, int selectedId, const EdgeGuide* edge = nullptr);
int sampleDepth(const Point (&points)[3], const uint16_t (&depths)[3], int x, int y);
void selectionOutline(Rect area);
void objectOutlines(Rect viewport, Rect selection, int activeId);
void label(int x, int y, const char* value, int color);
void number(int x, int y, int value, int color);
void fixed(int x, int y, int value, int color);

} // namespace nano::draw
