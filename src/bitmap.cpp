#include <tonc.h>

#include "bitmap.hpp"
#include "model.hpp"

namespace nano::draw {

static uint16_t* page;
alignas(4) static EWRAM_BSS uint16_t base[Width*Height/2];
static int depthStride;
static uint8_t* faceIds;
static uint8_t precedingFaces[Width];
static bool hasBase;
static Rect clip;
static int right, bottom;

static constexpr uint8_t Palette[][3] = {
    {18,22,29},{32,39,49},{27,33,42},{42,51,63},{60,71,85},{226,234,243},
    {164,184,202},{104,126,147},{255,165,71},{132,77,33},{249,98,100},
    {123,214,120},{111,170,255},{48,57,67},{65,76,90},{10,13,19},
    {255,255,255},{116,151,185},{24,29,37},{250,206,131},
    {40,47,57},{52,63,77}
};

static int rgb(int r, int g, int b) { return RGB15(r>>3,g>>3,b>>3); }

void init() {
    REG_DISPCNT = DCNT_MODE4 | DCNT_BG2 | DCNT_BLANK;
    REG_BG2CNT = 0;
    REG_BG2PA = REG_BG2PD = 0x100;
    REG_BG2PB = REG_BG2PC = 0;
    REG_BG2X = REG_BG2Y = 0;
    REG_BLDCNT = 0;
    for (unsigned i=0; i<sizeof(Palette)/sizeof(Palette[0]); ++i) {
        pal_bg_mem[i] = rgb(Palette[i][0],Palette[i][1],Palette[i][2]);
    }
    pal_bg_mem[SelectedMask|Orange] = pal_bg_mem[Orange];
    constexpr int lighting[] = {141,170,198,228,256};
    for (int i=0; i<16; ++i) {
        for (int j=0; j<5; ++j) {
            const int index = Material+i*5+j;
            pal_bg_mem[index] = rgb(Colors[i][0]*lighting[j]>>8,
                                    Colors[i][1]*lighting[j]>>8,
                                    Colors[i][2]*lighting[j]>>8);
            pal_bg_mem[index|SelectedMask] = pal_bg_mem[index];
        }
    }
}

static void transfer(const void* source, void* target, unsigned mode) {
    REG_DMA3SAD = reinterpret_cast<uint32_t>(source);
    REG_DMA3DAD = reinterpret_cast<uint32_t>(target);
    REG_DMA3CNT = mode | DMA_32 | DMA_ENABLE | (Width*Height/4);
    // Allow the hardware's startup delay before accessing DMA registers again.
    asm volatile("nop\n\tnop" ::: "memory");
    while (REG_DMA3CNT & DMA_ENABLE) {}
}

void begin() {
    page = (REG_DISPCNT & DCNT_PAGE) ? vid_mem : vid_mem_back;
    bounds(Screen);
    static uint32_t clearWord = 0;
    const void* source = hasBase ? static_cast<const void*>(base) : &clearWord;
    transfer(source,page,hasBase ? 0 : DMA_SRC_FIXED);
}

void cacheBase() {
    transfer(page,base,0);
    hasBase = true;
}

int cacheBytes() { return sizeof(base); }

void present() {
    REG_DISPCNT = DCNT_MODE4 | DCNT_BG2 | (page == vid_mem_back ? DCNT_PAGE : 0);
}

void bounds(Rect rect) {
    clip = rect;
    right = rect.x+rect.w;
    bottom = rect.y+rect.h;
}

static inline void put(int x, int y, int color) {
    volatile uint16_t& cell = page[y*(Width/2)+(x>>1)];
    if (x&1) cell = (cell&0xFF)|(color<<8);
    else cell = (cell&0xFF00)|color;
}

IWRAM_CODE void pixel(int x, int y, int color) {
    if (x >= clip.x && x < right && y >= clip.y && y < bottom) put(x,y,color);
}

static inline int min(int a, int b) { return a < b ? a : b; }
static inline int max(int a, int b) { return a > b ? a : b; }

static inline void span(int x0, int x1, int y, int color) {
    x0 = max(x0,clip.x);
    x1 = min(x1,right);
    if (x0 >= x1) return;
    if (x0&1) put(x0++,y,color);
    if (x1&1) put(--x1,y,color);
    uint16_t* dst = page+y*(Width/2)+(x0>>1);
    const uint16_t pair = color | (color<<8);
    if ((x0&2) && x0 < x1) {
        *dst++ = pair;
        x0 += 2;
    }
    if (x1-x0 >= 4) {
        const unsigned count = (x1-x0)>>2;
        memset32(dst,uint32_t(pair)|(uint32_t(pair)<<16),count);
        dst += count*2;
        x0 += count*4;
    }
    if (x0 < x1) *dst = pair;
}

IWRAM_CODE void box(int x, int y, int w, int h, int color) {
    const int y1 = min(y+h,bottom);
    for (int row=max(y,clip.y); row<y1; ++row) span(x,x+w,row,color);
}

void frame(int x, int y, int w, int h, int color) {
    box(x,y,w,1,color);
    box(x,y+h-1,w,1,color);
    box(x,y+1,1,h-2,color);
    box(x+w-1,y+1,1,h-2,color);
}

// Outline only the selected pixels that survived the solid pass. Keep their
// selection bit set so writing the outline cannot change adjacent tests.
IWRAM_CODE void selectionOutline(Rect area) {
    const int x0 = max(area.x,clip.x), x1 = min(area.x+area.w,right);
    const int y0 = max(area.y,clip.y), y1 = min(area.y+area.h,bottom);
    constexpr int stride = Width/2;
    for (int y=y0; y<y1; ++y) {
        volatile uint16_t* row = page+y*stride;
        for (int x=x0; x<x1; ++x) {
            const int index = x>>1;
            const int shift = (x&1)*8;
            const int mask = SelectedMask<<shift;
            const uint16_t word = row[index];
            if (!(word&mask)) continue;
            const bool west = x > clip.x && !(x&1 ? word&SelectedMask : row[index-1]&(SelectedMask<<8));
            const bool east = x+1 < right && !(x&1 ? row[index+1]&SelectedMask : word&(SelectedMask<<8));
            if (west || east || (y > clip.y && !(row[index-stride]&mask)) ||
                (y+1 < bottom && !(row[index+stride]&mask))) {
                row[index] = (word&~(255<<shift))|((Orange|SelectedMask)<<shift);
            }
        }
    }
}

static int multiplyDivide(int a, int b, int divisor) {
    if (a >= -32767 && a <= 32767 && b >= -32767 && b <= 32767) return a*b/divisor;
    return int(int64_t(a)*b/divisor);
}

static int outcode(int x, int y, Rect r) {
    return (x < r.x ? 1 : x >= r.x+r.w ? 2 : 0) |
           (y < r.y ? 4 : y >= r.y+r.h ? 8 : 0);
}

bool clipLine(int& x0, int& y0, int& x1, int& y1, Rect r) {
    int a = outcode(x0,y0,r), b = outcode(x1,y1,r);
    while (a|b) {
        if (a&b) return false;
        const int mask = a ? a : b;
        int x, y;
        if (mask&12) {
            y = mask&4 ? r.y : r.y+r.h-1;
            x = x0+multiplyDivide(x1-x0,y-y0,y1-y0);
        } else {
            x = mask&1 ? r.x : r.x+r.w-1;
            y = y0+multiplyDivide(y1-y0,x-x0,x1-x0);
        }
        if (a) {
            x0 = x; y0 = y; a = outcode(x,y,r);
        } else {
            x1 = x; y1 = y; b = outcode(x,y,r);
        }
    }
    return true;
}

IWRAM_CODE void line(int x0, int y0, int x1, int y1, int color) {
    if (!clipLine(x0,y0,x1,y1,clip)) return;
    const int dx = x1 >= x0 ? x1-x0 : x0-x1;
    const int dy = y1 >= y0 ? y1-y0 : y0-y1;
    const int sx = x0 < x1 ? 1 : -1;
    const int sy = y0 < y1 ? 1 : -1;
    int error = dx-dy;
    volatile uint16_t* row = page+y0*(Width/2);
    const int advance = sy*(Width/2);
    const int high = color<<8;
    for (;;) {
        volatile uint16_t& cell = row[x0>>1];
        if (x0&1) cell = (cell&255)|high;
        else cell = (cell&0xFF00)|color;
        if (x0 == x1 && y0 == y1) break;
        const int twice = error*2;
        if (twice > -dy) { error -= dy; x0 += sx; }
        if (twice < dx) { error += dx; y0 += sy; row += advance; }
    }
}

struct Reciprocals {
    uint16_t ratio[256]{};
    constexpr Reciprocals() {
        for (int i=2; i<256; ++i) ratio[i] = 65536/i;
    }
};

static constexpr Reciprocals reciprocal;

static inline int slope(Point a, Point b) {
    const int height = b.y-a.y;
    const int width = b.x-a.x;
    if (height == 1) return width*4096;
    const int rise = width < 0 ? -width : width;
    if (height < 256 && rise*height < 65536) {
        const int fixed = rise*reciprocal.ratio[height]>>4;
        return width < 0 ? -fixed : fixed;
    }
    return width*4096/height;
}

int depthRows(int width, bool guides) {
    const unsigned stride = (width+1)&~1;
    return sizeof(base)/(stride*(guides ? 3 : 2));
}

void beginDepth(Rect area, bool guides) {
    // begin() already restored the cached image. Reuse that storage for
    // depth and, in solid Face mode, the visible face IDs for this strip.
    bounds(area);
    depthStride = (area.w+1)&~1;
    const int pixels = depthStride*area.h;
    faceIds = guides ? reinterpret_cast<uint8_t*>(base+pixels) : nullptr;
    memset32(base,0,(pixels*(guides ? 3 : 2)+3)/4);
}

static inline bool faceBoundary(int face, int other, int selected) {
    // Give one side of each shared boundary the dark guide pixel. The
    // selected side is drawn by the same silhouette pass as Object mode.
    return face > other && (!selected || other != selected);
}

static inline bool closeToEdge(const EdgeGuide& edge, int x, int y) {
    if (x < min(edge.from.x,edge.to.x)-1 || x > max(edge.from.x,edge.to.x)+1 ||
        y < min(edge.from.y,edge.to.y)-1 || y > max(edge.from.y,edge.to.y)+1) return false;
    const int dx = edge.to.x-edge.from.x, dy = edge.to.y-edge.from.y;
    // Pixels sit at half-integer centers. The tolerance admits the stair
    // steps of the filled boundary without tinting nearby unrelated edges.
    const int cross = dx*(2*(y-edge.from.y)+1)-dy*(2*(x-edge.from.x)+1);
    const int limit = 2*((dx < 0 ? -dx : dx)+(dy < 0 ? -dy : dy));
    return cross >= -limit && cross <= limit;
}

IWRAM_CODE void faceGuides(Rect viewport, Rect activeBounds, int selectedId, const EdgeGuide* edge) {
    const int x0 = max(clip.x,activeBounds.x), x1 = min(right,activeBounds.x+activeBounds.w);
    const int y0 = max(clip.y,activeBounds.y), y1 = min(bottom,activeBounds.y+activeBounds.h);
    const bool* incident = edge ? edge->incidentFaces : nullptr;
    if (clip.y > viewport.y) {
        // The preceding strip could not check its bottom neighbor until
        // this strip had depth-tested its first row.
        const int y = clip.y-1;
        for (int x=x0; x<x1; ++x) {
            const int i = x-clip.x;
            const int above = precedingFaces[i], next = faceIds[i];
            if (above == selectedId || !faceBoundary(above,next,selectedId)) continue;
            if (incident && incident[above] && (!next || incident[next]) && closeToEdge(*edge,x,y)) {
                put(x,y,Orange);
            } else {
                const uint16_t pair = page[y*(Width/2)+(x>>1)];
                const int old = (pair>>((x&1)*8))&255;
                if (old != Orange) put(x,y,Shadow);
            }
        }
    }
    for (int y=y0; y<y1; ++y) {
        const uint8_t* row = faceIds+(y-clip.y)*depthStride;
        const bool hasAbove = y > viewport.y;
        const uint8_t* above = y == clip.y ? precedingFaces : row-depthStride;
        for (int x=x0; x<x1; ++x) {
            const int i = x-clip.x, face = row[i];
            if (!face || face == selectedId) continue;
            const int west = x > clip.x ? row[i-1] : face;
            const int east = x+1 < right ? row[i+1] : face;
            const int north = hasAbove ? above[i] : face;
            const int south = y+1 < bottom ? row[i+depthStride] : face;
            const bool w = faceBoundary(face,west,selectedId), e = faceBoundary(face,east,selectedId);
            const bool n = faceBoundary(face,north,selectedId), s = faceBoundary(face,south,selectedId);
            if (!(w || e || n || s)) continue;
            const bool highlight = incident && incident[face] &&
                ((w && (!west || incident[west])) || (e && (!east || incident[east])) ||
                 (n && (!north || incident[north])) || (s && (!south || incident[south]))) &&
                closeToEdge(*edge,x,y);
            put(x,y,highlight ? Orange : Shadow);
        }
    }
    if (bottom < viewport.y+viewport.h) {
        const uint8_t* last = faceIds+(clip.h-1)*depthStride;
        for (int i=0; i<viewport.w; ++i) precedingFaces[i] = last[i];
    }
}

IWRAM_CODE void objectOutlines(Rect viewport, Rect selection, int activeId) {
    const int x0 = max(clip.x,selection.x), x1 = min(right,selection.x+selection.w);
    const int y0 = max(clip.y,selection.y), y1 = min(bottom,selection.y+selection.h);
    if (clip.y > viewport.y) {
        const int y = clip.y-1;
        for (int x=x0; x<x1; ++x) {
            const int i = x-clip.x, id = precedingFaces[i];
            if (id && id != faceIds[i]) put(x,y,id == activeId ? Gold : Orange);
        }
    }
    for (int y=y0; y<y1; ++y) {
        const uint8_t* row = faceIds+(y-clip.y)*depthStride;
        const uint8_t* above = y == clip.y ? precedingFaces : row-depthStride;
        for (int x=x0; x<x1; ++x) {
            const int i = x-clip.x, id = row[i];
            if (!id) continue;
            if ((x > clip.x && id != row[i-1]) || (x+1 < right && id != row[i+1]) ||
                (y > viewport.y && id != above[i]) || (y+1 < bottom && id != row[i+depthStride])) {
                put(x,y,id == activeId ? Gold : Orange);
            }
        }
    }
    if (bottom < viewport.y+viewport.h) {
        const uint8_t* last = faceIds+(clip.h-1)*depthStride;
        for (int i=0; i<viewport.w; ++i) precedingFaces[i] = last[i];
    }
}

constexpr int DepthBits = 8;
constexpr int DepthUnit = 1<<DepthBits;

template<typename Fixed>
struct DepthPlane {
    Fixed x, y, origin;
};

static inline int64_t gradient(int64_t numerator, int64_t area) {
    if (numerator >= -2147483647 && numerator <= 2147483647 &&
        area >= -2147483647 && area <= 2147483647) {
        return int(numerator)/int(area);
    }
    return numerator/area;
}

static DepthPlane<int64_t> depthPlane(const Point (&points)[3], const uint16_t (&depths)[3]) {
    const Point a = points[0], b = points[1], c = points[2];
    const int bx = b.x-a.x, by = b.y-a.y, cx = c.x-a.x, cy = c.y-a.y;
    const int bz = int(depths[1])-depths[0];
    const int cz = int(depths[2])-depths[0];
    const int64_t area = int64_t(bx)*cy-int64_t(by)*cx;
    const int64_t origin = int(depths[0])*DepthUnit;
    if (!area) return {0,0,origin};
    const int64_t x = gradient((int64_t(bz)*cy-int64_t(cz)*by)*DepthUnit,area);
    const int64_t y = gradient((int64_t(bx)*cz-int64_t(cx)*bz)*DepthUnit,area);
    // Depth is evaluated at pixel centers, matching the span coverage.
    return {x,y,origin-x*a.x-y*a.y+(x+y)/2};
}

int sampleDepth(const Point (&points)[3], const uint16_t (&depths)[3], int x, int y) {
    const auto plane = depthPlane(points,depths);
    const int64_t z = (plane.origin+plane.x*x+plane.y*y)>>DepthBits;
    return z <= 0 ? 0 : z >= 65535 ? 65535 : int(z);
}

template<typename Fixed, bool Guides>
static inline void depthSpan(int x0, int x1, int y, int color, Fixed z, Fixed step, int faceId) {
    const int offset = (y-clip.y)*depthStride+(x0-clip.x);
    uint16_t* depth = base+offset;
    uint8_t* ids = Guides ? faceIds+offset : nullptr;
    volatile uint16_t* row = page+y*(Width/2);
    const int high = color<<8;
    while (x0 < x1) {
        const Fixed value = z>>DepthBits;
        if (value > *depth) {
            *depth = value < 65535 ? value : 65535;
            if constexpr (Guides) *ids = faceId;
            volatile uint16_t& cell = row[x0>>1];
            if (x0&1) cell = (cell&255)|high;
            else cell = (cell&0xFF00)|color;
        }
        ++x0;
        ++depth;
        if constexpr (Guides) ++ids;
        z += step;
    }
}

template<typename Fixed, bool Guides>
static IWRAM_CODE void half(Point a, Point b, Point c, Point d, int color,
                            const DepthPlane<Fixed>& plane, int faceId) {
    const int first = max(a.y,clip.y);
    const int last = min(b.y,bottom);
    if (first >= last) return;
    const int m0 = slope(a,b);
    const int m1 = slope(c,d);
    int x0 = a.x*4096 + m0*(first-a.y) + (m0>>1);
    int x1 = c.x*4096 + m1*(first-c.y) + (m1>>1);
    Fixed rowDepth = plane.origin+plane.y*first;
    for (int y=first; y<last; ++y) {
        const int lo = max((min(x0,x1)+2047)>>12,clip.x);
        const int hi = min((max(x0,x1)+2047)>>12,right);
        if (lo < hi) depthSpan<Fixed,Guides>(lo,hi,y,color,rowDepth+plane.x*lo,plane.x,faceId);
        x0 += m0;
        x1 += m1;
        rowDepth += plane.y;
    }
}

struct GradientReciprocals {
    uint32_t scale[512]{};
    constexpr GradientReciprocals() {
        for (unsigned i=1; i<512; ++i) scale[i] = 0x80000000u/i;
    }
};

static constexpr GradientReciprocals gradientReciprocals;

static inline int smallDivisorGradient(int numerator, unsigned divisor, uint32_t scale, bool flip) {
    const unsigned magnitude = numerator < 0 ? -numerator : numerator;
    unsigned quotient = (uint64_t(magnitude)*scale)>>31;
    // The rounded-down reciprocal can underestimate the quotient by one.
    if (magnitude-quotient*divisor >= divisor) ++quotient;
    return (numerator < 0) != flip ? -int(quotient) : int(quotient);
}

static inline bool compactPlane(const Point (&points)[3], const uint16_t (&depths)[3],
                                DepthPlane<int>& plane) {
    for (Point p : points) {
        if (p.x < -511 || p.x > 511 || p.y < -511 || p.y > 511) return false;
    }
    const Point a = points[0], b = points[1], c = points[2];
    const int bx = b.x-a.x, by = b.y-a.y, cx = c.x-a.x, cy = c.y-a.y;
    const int bz = int(depths[1])-depths[0], cz = int(depths[2])-depths[0];
    if (bz <= -4096 || bz >= 4096 || cz <= -4096 || cz >= 4096) return false;
    const int area = bx*cy-by*cx;
    if (!area) return false;
    const int nx = (bz*cy-cz*by)*DepthUnit, ny = (bx*cz-cx*bz)*DepthUnit;
    const unsigned divisor = area < 0 ? -area : area;
    int gx, gy;
    if (divisor < 512) {
        const uint32_t scale = gradientReciprocals.scale[divisor];
        gx = smallDivisorGradient(nx,divisor,scale,area < 0);
        gy = smallDivisorGradient(ny,divisor,scale,area < 0);
    } else {
        gx = nx/area;
        gy = ny/area;
    }
    if (gx <= -262144 || gx >= 262144 || gy <= -262144 || gy >= 262144) return false;
    plane = {gx,gy,int(depths[0])*DepthUnit-gx*a.x-gy*a.y+(gx+gy)/2};
    return true;
}

template<typename Fixed>
static inline void fillTriangle(Point a, Point b, Point c, int color,
                                const DepthPlane<Fixed>& plane, int faceId) {
    if (faceIds) {
        half<Fixed,true>(a,b,a,c,color,plane,faceId);
        half<Fixed,true>(b,c,a,c,color,plane,faceId);
    } else {
        half<Fixed,false>(a,b,a,c,color,plane,0);
        half<Fixed,false>(b,c,a,c,color,plane,0);
    }
}

IWRAM_CODE void triangle(const Point (&points)[3], const uint16_t (&depths)[3], int color, int faceId) {
    Point a = points[0], b = points[1], c = points[2];
    if (a.y > b.y) { const Point tmp=a; a=b; b=tmp; }
    if (b.y > c.y) { const Point tmp=b; b=c; c=tmp; }
    if (a.y > b.y) { const Point tmp=a; a=b; b=tmp; }
    if (a.y >= bottom || c.y <= clip.y) return;
    DepthPlane<int> compact;
    if (compactPlane(points,depths,compact)) {
        fillTriangle(a,b,c,color,compact,faceId);
    } else {
        const auto plane = depthPlane(points,depths);
        fillTriangle(a,b,c,color,plane,faceId);
    }
}

// 5x7 glyphs with a one-pixel advance gap. Lowercase shares uppercase forms.
static const uint8_t Glyphs[][7] = {
    {0,0,0,0,0,0,0},       // space
    {4,4,4,4,4,0,4},       // !
    {10,10,10,0,0,0,0},    // "
    {10,31,10,10,31,10,0}, // #
    {4,15,20,14,5,30,4},   // $
    {25,26,2,4,8,11,19},   // %
    {12,18,20,8,21,18,13}, // &
    {4,4,8,0,0,0,0},       // '
    {2,4,8,8,8,4,2},       // (
    {8,4,2,2,2,4,8},       // )
    {0,21,14,31,14,21,0},  // *
    {0,4,4,31,4,4,0},     // +
    {0,0,0,0,0,4,8},      // ,
    {0,0,0,31,0,0,0},     // -
    {0,0,0,0,0,0,4},      // .
    {1,2,2,4,8,8,16},     // /
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
    {6,8,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
    {14,17,17,15,1,2,12},
    {0,0,4,0,4,0,0},{0,0,4,0,4,4,8},{2,4,8,16,8,4,2},
    {0,0,31,0,31,0,0},{8,4,2,1,2,4,8},{14,17,1,2,4,0,4},
    {14,17,23,21,23,16,14},
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30},{31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},{14,4,4,4,4,4,14},
    {7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},{14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16},{14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},{17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31}
};

static IWRAM_CODE void glyph(int x, int y, char value, int color) {
    if (value >= 'a' && value <= 'z') value -= 'a'-'A';
    if (value <= ' ' || value > 'Z') return;
    const uint8_t* shape = Glyphs[value-' '];
    if (x >= clip.x && x+4 < right && y >= clip.y && y+6 < bottom) {
        for (int row=0; row<7; ++row) {
            unsigned bits = shape[row];
            for (int col=4; bits; --col, bits>>=1) if (bits&1) put(x+col,y+row,color);
        }
    } else {
        for (int row=0; row<7; ++row) {
            unsigned bits = shape[row];
            for (int col=4; bits; --col, bits>>=1) if (bits&1) pixel(x+col,y+row,color);
        }
    }
}

void label(int x, int y, const char* value, int color) {
    while (*value) {
        glyph(x,y,*value++,color);
        x += 6;
    }
}

void number(int x, int y, int value, int color) {
    if (value < 0) {
        glyph(x,y,'-',color);
        x += 6;
        value = -value;
    }
    char digits[11];
    int count = 0;
    do {
        digits[count++] = '0'+value%10;
        value /= 10;
    } while (value);
    while (count) {
        glyph(x,y,digits[--count],color);
        x += 6;
    }
}

void fixed(int x, int y, int value, int color) {
    const int absolute = value < 0 ? -value : value;
    const int hundredths = (absolute*100+128)>>8;
    if (value < 0 && hundredths) {
        glyph(x,y,'-',color);
        x += 6;
    }
    const int whole = hundredths/100;
    number(x,y,whole,color);
    const int width = whole >= 100 ? 18 : whole >= 10 ? 12 : 6;
    glyph(x+width,y,'.',color);
    glyph(x+width+6,y,'0'+(hundredths/10)%10,color);
    glyph(x+width+12,y,'0'+hundredths%10,color);
}

} // namespace nano::draw
