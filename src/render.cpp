#include <tonc.h>

#include "render.hpp"

namespace nano {

using draw::Point;
using draw::Rect;
constexpr int Near = 96;
constexpr int MaxTriangles = MaxObjects*MaxFaces*4;

using Projected = Point;

struct CameraPoint {
    Vec position;
    Projected projected;
    uint16_t depth;
};

struct Triangle {
    Point points[3];
    uint16_t depths[3];
    uint8_t slotAndSide, face;

    int slot() const { return slotAndSide&127; }
    bool back() const { return slotAndSide&128; }
};

struct MeshFace {
    uint8_t triangles[2][3];
    uint8_t frontInk, backInk;
    bool twoSided;
};

struct Geometry {
    Vec points[MaxObjects][MaxVertices];
    MeshFace faces[MaxObjects][MaxFaces];
};

struct Frame {
    CameraPoint points[MaxObjects][MaxVertices];
    bool frontFaces[MaxObjects][MaxFaces];
    bool frontVertices[MaxObjects][MaxVertices];
    bool usedVertices[MaxObjects][MaxVertices];
    Triangle triangles[MaxTriangles];
    int count;
};

struct CameraView {
    Vec target;
    Rect viewport;
    int yawC, yawS, pitchC, pitchS, distance, ortho, focal, cx, cy;
};

static EWRAM_BSS Frame frame;
static EWRAM_BSS Geometry geometry;
static CameraView view;

static int absInt(int v) { return v < 0 ? -v : v; }

static Vec cameraSpace(Vec point) {
    const Vec p = sub(point,view.target);
    const int sideways = (p.x*view.yawC-p.y*view.yawS)>>12;
    const int along = (p.x*view.yawS+p.y*view.yawC)>>12;
    return {sideways,(along*view.pitchS+p.z*view.pitchC)>>12,
            ((along*view.pitchC-p.z*view.pitchS)>>12)+view.distance};
}

static IWRAM_CODE Projected project(Vec p) {
    const int divisor = view.ortho ? view.distance : p.z;
    return {view.cx+p.x*view.focal/divisor,view.cy-p.y*view.focal/divisor};
}

static Vec intersection(Vec back, Vec front) {
    const int ratio = (Near-back.z)*4096/(front.z-back.z);
    return {back.x+((front.x-back.x)*ratio>>12),back.y+((front.y-back.y)*ratio>>12),Near};
}

static bool screenLine(CameraPoint a, CameraPoint b, int& x, int& y, int& u, int& v) {
    if (a.position.z < Near && b.position.z < Near) return false;
    if (a.position.z < Near) a.projected = project(intersection(a.position,b.position));
    if (b.position.z < Near) b.projected = project(intersection(b.position,a.position));
    x = a.projected.x; y = a.projected.y; u = b.projected.x; v = b.projected.y;
    return true;
}

static uint16_t depthValue(int z) {
    // Reciprocal depth interpolates linearly in perspective screen space.
    return view.ortho ? 65535-clamp(z/2,0,65534) : (Near*65535+z/2)/z;
}

static IWRAM_CODE CameraPoint cached(Vec p, bool raster = true) {
    const Vec camera = cameraSpace(p);
    if (camera.z < Near) return {camera,{},0};
    return {camera,project(camera),raster ? depthValue(camera.z) : uint16_t(0)};
}

static void renderLine(CameraPoint a, CameraPoint b, int ink) {
    int x, y, u, v;
    if (!screenLine(a,b,x,y,u,v)) return;
    if (x > u || (x == u && y > v)) {
        const int oldX = x, oldY = y;
        x = u; y = v; u = oldX; v = oldY;
    }
    draw::line(x,y,u,v,ink);
}

static void worldLine(Vec a, Vec b, int ink) { renderLine(cached(a,false),cached(b,false),ink); }

static inline int side(Projected a, Projected b, Projected c) {
    const int x = b.x-a.x, y = b.y-a.y, u = c.x-a.x, v = c.y-a.y;
    if ((absInt(x)|absInt(y)|absInt(u)|absInt(v)) < 32768) return x*v-y*u;
    const int64_t area = int64_t(x)*v-int64_t(y)*u;
    return (area > 0)-(area < 0);
}

static int shade(Vec normal) {
    const int length = absInt(normal.x)+absInt(normal.y)+absInt(normal.z);
    if (!length) return 2;
    const int light = -normal.x+normal.y+normal.z*2;
    if (light < -length) return 0;
    if (light < 0) return 1;
    if (light < length) return 2;
    if (light*2 < length*3) return 3;
    return 4;
}

struct FaceLink {
    uint16_t key;
    uint8_t face, count;
};

struct Topology {
    FaceLink edges[1024];
    uint8_t parent[MaxFaces];
    bool open[MaxFaces];

    int root(int f) {
        while (parent[f] != f) {
            parent[f] = parent[parent[f]];
            f = parent[f];
        }
        return f;
    }
};

static Topology topology;

static void classifySurfaces(const Object& object, MeshFace* meshes) {
    topology = {};
    for (int f=0; f<object.faces; ++f) topology.parent[f] = f;
    for (int f=0; f<object.faces; ++f) {
        const Face& face = object.polygons[f];
        for (int i=0; i<face.count; ++i) {
            int a = face.v[i], b = face.v[(i+1)%face.count];
            if (a > b) { const int tmp = a; a = b; b = tmp; }
            const unsigned key = a*MaxVertices+b+1;
            unsigned index = ((key*40503u)>>6)&1023;
            while (topology.edges[index].key && topology.edges[index].key != key) index = (index+1)&1023;
            FaceLink& edge = topology.edges[index];
            if (!edge.count) edge = {uint16_t(key),uint8_t(f),1};
            else {
                ++edge.count;
                topology.parent[topology.root(f)] = topology.root(edge.face);
            }
        }
    }
    for (const FaceLink& edge : topology.edges) {
        if (edge.count && edge.count != 2) topology.open[topology.root(edge.face)] = true;
    }
    for (int f=0; f<object.faces; ++f) meshes[f].twoSided = topology.open[topology.root(f)];
}

void prepareGeometry(const Scene& scene, bool topologyChanged) {
    for (int s=0; s<MaxObjects; ++s) {
        const Object& object = scene.objects[s];
        if (!object.used || object.hidden) continue;
        Vec* points = geometry.points[s];
        for (int i=0; i<object.vertices; ++i) points[i] = world(object,object.points[i].vec());
        if (topologyChanged) classifySurfaces(object,geometry.faces[s]);
        for (int f=0; f<object.faces; ++f) {
            const Face& face = object.polygons[f];
            MeshFace& mesh = geometry.faces[s][f];
            triangulate(object,face,mesh.triangles);
            const uint8_t* v = mesh.triangles[0];
            const Vec e = sub(points[v[1]],points[v[0]]), g = sub(points[v[2]],points[v[0]]);
            const Vec normal = cross({e.x>>3,e.y>>3,e.z>>3},{g.x>>3,g.y>>3,g.z>>3});
            const int ink = draw::Material+face.color*5;
            mesh.frontInk = ink+shade(normal);
            if (mesh.twoSided) mesh.backInk = ink+shade({-normal.x,-normal.y,-normal.z});
        }
    }
}

void frameProjectPreview(Scene& scene, Rect viewport) {
    Vec low{INT32_MAX,INT32_MAX,INT32_MAX}, high{INT32_MIN,INT32_MIN,INT32_MIN};
    bool found = false;
    for (int i=0; i<MaxObjects; ++i) {
        const Object& object = scene.objects[i];
        if (!object.used || object.hidden) continue;
        for (int j=0; j<object.vertices; ++j) {
            const Vec p = geometry.points[i][j];
            low = {p.x < low.x ? p.x : low.x,p.y < low.y ? p.y : low.y,p.z < low.z ? p.z : low.z};
            high = {p.x > high.x ? p.x : high.x,p.y > high.y ? p.y : high.y,p.z > high.z ? p.z : high.z};
            found = true;
        }
    }
    if (!found) return;
    scene.camera.target = vertex({(low.x+high.x)/2,(low.y+high.y)/2,(low.z+high.z)/2},32767);
    const Vec center = scene.camera.target.vec();
    const Vertex yaw{0,0,scene.camera.yaw}, pitch{scene.camera.pitch,0,0};
    const int focal = (viewport.h*114+61)/123;
    const int halfWidth = viewport.w/2-5, halfHeight = viewport.h/2-5;
    int distance = MinDistance;
    for (int i=0; i<MaxObjects; ++i) {
        const Object& object = scene.objects[i];
        if (!object.used || object.hidden) continue;
        for (int j=0; j<object.vertices; ++j) {
            const Vec p = rotate(rotate(sub(geometry.points[i][j],center),yaw),pitch);
            const int horizontal = (absInt(p.x)*focal+halfWidth-1)/halfWidth;
            const int vertical = (absInt(p.z)*focal+halfHeight-1)/halfHeight;
            const int along = scene.orthographic ? 0 : p.y;
            const int extent = (horizontal > vertical ? horizontal : vertical)-along;
            if (extent > distance) distance = extent;
            if (Near-p.y > distance) distance = Near-p.y;
        }
    }
    scene.camera.distance = clamp(distance,MinDistance,32767);
}

static IWRAM_CODE bool submit(const CameraPoint& a, const CameraPoint& b, const CameraPoint& c,
                          int slot, int face, bool twoSided) {
    const Projected p = a.projected, q = b.projected, s = c.projected;
    const int facing = side(p,q,s);
    if (!facing || (facing > 0 && !twoSided)) return false;
    const Rect r = view.viewport;
    if ((p.x < r.x && q.x < r.x && s.x < r.x) ||
        (p.y < r.y && q.y < r.y && s.y < r.y) ||
        (p.x >= r.x+r.w && q.x >= r.x+r.w && s.x >= r.x+r.w) ||
        (p.y >= r.y+r.h && q.y >= r.y+r.h && s.y >= r.y+r.h)) return true;
    frame.triangles[frame.count++] = {{p,q,s},{a.depth,b.depth,c.depth},
                                      uint8_t(slot|(facing > 0 ? 128 : 0)),uint8_t(face)};
    return true;
}

static IWRAM_CODE bool collectTriangle(const CameraPoint& a, const CameraPoint& b, const CameraPoint& c,
                                        int slot, int face, bool twoSided) {
    const bool aIn = a.position.z >= Near, bIn = b.position.z >= Near, cIn = c.position.z >= Near;
    if (aIn && bIn && cIn) return submit(a,b,c,slot,face,twoSided);
    if (!aIn && !bIn && !cIn) return false;
    const CameraPoint* input[] = {&a,&b,&c};
    CameraPoint clipped[4];
    int count = 0;
    for (int i=0; i<3; ++i) {
        const CameraPoint& previous = *input[(i+2)%3];
        const CameraPoint& current = *input[i];
        const bool prevIn = previous.position.z >= Near;
        const bool currIn = current.position.z >= Near;
        if (prevIn != currIn) {
            const Vec p = prevIn ? intersection(current.position,previous.position)
                                 : intersection(previous.position,current.position);
            clipped[count++] = {p,project(p),depthValue(Near)};
        }
        if (currIn) clipped[count++] = current;
    }
    bool visible = submit(clipped[0],clipped[1],clipped[2],slot,face,twoSided);
    if (count == 4) visible |= submit(clipped[0],clipped[2],clipped[3],slot,face,twoSided);
    return visible;
}

static void drawGuides(bool grid, bool axes) {
    if (!grid && !axes) return;
    int step = Unit;
    while (view.distance > step*14) step *= 2;
    constexpr int lines = 7;
    const int radius = lines*step;
    const int x = (view.target.x/step)*step, y = (view.target.y/step)*step;
    const int minor = view.pitchS < 0 ? draw::GridUnder : draw::Grid;
    const int major = view.pitchS < 0 ? draw::GridUnderMajor : draw::GridMajor;
    if (grid) {
        for (int i=-lines; i<=lines; ++i) {
            const int u = x+i*step, v = y+i*step;
            if (u || !axes) worldLine({u,y-radius,0},{u,y+radius,0},u%(5*step) ? minor : major);
            if (v || !axes) worldLine({x-radius,v,0},{x+radius,v,0},v%(5*step) ? minor : major);
        }
    }
    if (!axes) return;
    if (absInt(y) <= radius) worldLine({x-radius,0,0},{x+radius,0,0},draw::AxisX);
    if (absInt(x) <= radius) worldLine({0,y-radius,0},{0,y+radius,0},draw::AxisY);
    worldLine({0,0,0},{0,0,2*step},draw::AxisZ);
}

static void drawEditOverlay(const Object& object, int slot, bool wire, bool active, Mode mode, Selection sel) {
    const CameraPoint* points = frame.points[slot];
    if (wire) {
        for (int f=0; f<object.faces; ++f) {
            const Face& face = object.polygons[f];
            const int color = active ? (mode == ObjectMode ? draw::Orange : draw::Steel) :
                                       draw::Material+face.color*5+3;
            for (int i=0; i<face.count; ++i) {
                renderLine(points[face.v[i]],points[face.v[(i+1)%face.count]],color);
            }
        }
        if (active && mode == FaceMode && sel.index >= 0 && sel.index < object.faces) {
            const Face& face = object.polygons[sel.index];
            for (int i=0; i<face.count; ++i) {
                renderLine(points[face.v[i]],points[face.v[(i+1)%face.count]],draw::Orange);
            }
        }
        if (active && mode == EdgeMode) {
            uint8_t edge[4];
            if (selectedVertices(object,mode,sel,edge) == 2) {
                renderLine(points[edge[0]],points[edge[1]],draw::Orange);
            }
        }
    }
    if (active && mode == VertexMode) {
        for (int i=0; i<object.vertices; ++i) {
            const CameraPoint& p = points[i];
            if (p.position.z < Near) continue;
            const bool chosen = sel.index == i || sel.second == i;
            if (!wire && frame.usedVertices[slot][i] && !frame.frontVertices[slot][i] && !chosen) continue;
            const int r = chosen ? 2 : 1;
            draw::box(p.projected.x-r-1,p.projected.y-r-1,r*2+3,r*2+3,draw::Black);
            draw::box(p.projected.x-r,p.projected.y-r,r*2+1,r*2+1,chosen ? draw::Orange : draw::Text);
        }
    }
}

static bool edgeGuide(const Scene& scene, Selection selected, bool (&incident)[MaxFaces+1],
                      draw::EdgeGuide& guide) {
    const Object& object = scene.objects[scene.active];
    uint8_t edge[4];
    if (selectedVertices(object,EdgeMode,selected,edge) != 2) return false;
    const CameraPoint* points = frame.points[scene.active];
    int x, y, u, v;
    if (!screenLine(points[edge[0]],points[edge[1]],x,y,u,v) || !draw::clipLine(x,y,u,v,view.viewport) ||
        (x == u && y == v)) return false;
    incident[0] = false;
    for (int f=0; f<object.faces; ++f) incident[f+1] = faceHasEdge(object.polygons[f],edge[0],edge[1]);
    guide = {{x,y},{u,v},incident};
    return true;
}

static void drawGizmo(const Object& object, Mode mode, Selection sel, int axis, Transform tool) {
    if (mode != ObjectMode && sel.index < 0) return;
    const Vec pivot = world(object,selectionCenter(object,mode,sel));
    const CameraPoint origin = cached(pivot,false);
    if (origin.position.z < Near) return;
    const int length = clamp((view.ortho ? view.distance : origin.position.z)*21/view.focal,40,8192);
    constexpr int inks[] = {draw::AxisX,draw::AxisY,draw::AxisZ};
    constexpr const char* letters[] = {"X","Y","Z"};
    for (int i=0; i<3; ++i) {
        Vec offset{i == 0 ? length : 0,i == 1 ? length : 0,i == 2 ? length : 0};
        if (mode != ObjectMode || (axis >= 0 && tool == Scale)) {
            offset = rotate(offset,object.angle);
        } else if (axis >= 0 && tool == Rotate) {
            const Vertex basis{0,int16_t(i == 0 ? object.angle.y : 0),
                                 int16_t(i != 2 ? object.angle.z : 0)};
            offset = rotate(offset,basis);
        }
        const CameraPoint tip = cached(add(pivot,offset),false);
        const int ink = axis < 0 || axis == i ? inks[i] : draw::Dim;
        renderLine(origin,tip,ink);
        if (tip.position.z >= Near) {
            const int x = tip.projected.x, y = tip.projected.y;
            draw::box(x-1,y-1,3,3,ink);
            draw::label(x+3,y-4,letters[i],ink);
        }
    }
    draw::box(origin.projected.x-1,origin.projected.y-1,3,3,draw::Orange);
}

IWRAM_CODE RenderStats render(const Scene& scene, Rect viewport, Mode mode, Selection selected,
                              ObjectMask objects, bool gizmoVisible, int gizmoAxis, Transform gizmoTool) {
    const Camera& camera = scene.camera;
    view = {camera.target.vec(),viewport,cosine(camera.yaw),sine(camera.yaw),
            cosine(camera.pitch),sine(camera.pitch),camera.distance,scene.orthographic,
            (viewport.h*114+61)/123,viewport.x+viewport.w/2,viewport.y+viewport.h/2};
    draw::bounds(viewport);
    draw::box(viewport.x,viewport.y,viewport.w,viewport.h,draw::View);
    drawGuides(scene.grid,!scene.hideAxes);
    frame.count = 0;
    RenderStats stats{};
    for (int s=0; s<MaxObjects; ++s) {
        const Object& object = scene.objects[s];
        if (!object.used) continue;
        ++stats.objects;
        if (object.hidden) continue;
        stats.vertices += object.vertices;
        stats.faces += object.faces;
        for (int i=0; i<object.vertices; ++i) {
            frame.points[s][i] = cached(geometry.points[s][i]);
            frame.usedVertices[s][i] = frame.frontVertices[s][i] = false;
        }
        for (int f=0; f<object.faces; ++f) {
            const Face& face = object.polygons[f];
            const MeshFace& mesh = geometry.faces[s][f];
            const int count = face.count-2;
            stats.triangles += count;
            bool front = false;
            const CameraPoint* points = frame.points[s];
            for (int j=0; j<count; ++j) {
                const uint8_t* v = mesh.triangles[j];
                front |= collectTriangle(points[v[0]],points[v[1]],points[v[2]],s,f,scene.wire || mesh.twoSided);
            }
            frame.frontFaces[s][f] = front;
            for (int i=0; i<face.count; ++i) {
                frame.usedVertices[s][face.v[i]] = true;
                if (front) frame.frontVertices[s][face.v[i]] = true;
            }
        }
    }
    const ObjectMask highlighted = mode == ObjectMode ? objects : objectBit(scene.active);
    if (!scene.wire && frame.count) {
        const bool guides = mode != ObjectMode && scene.active >= 0;
        const bool group = mode == ObjectMode && (objects&(objects-1));
        const int selectedId = mode == FaceMode ? selected.index+1 : 0;
        bool incident[MaxFaces+1];
        draw::EdgeGuide selectedEdge;
        const bool hasEdge = guides && mode == EdgeMode && edgeGuide(scene,selected,incident,selectedEdge);
        const int endX = viewport.x+viewport.w, endY = viewport.y+viewport.h;
        int left = endX, top = endY, right = viewport.x-1, bottom = viewport.y-1;
        int faceLeft = endX, faceTop = endY, faceRight = viewport.x-1, faceBottom = viewport.y-1;
        for (int i=0; i<frame.count; ++i) {
            const Triangle& t = frame.triangles[i];
            if (!(highlighted&objectBit(t.slot()))) continue;
            const bool highlight = mode == ObjectMode || (selectedId == t.face+1);
            for (Point p : t.points) {
                if (guides) {
                    if (p.x < faceLeft) faceLeft = p.x;
                    if (p.x > faceRight) faceRight = p.x;
                    if (p.y < faceTop) faceTop = p.y;
                    if (p.y > faceBottom) faceBottom = p.y;
                }
                if (highlight) {
                    if (p.x < left) left = p.x;
                    if (p.x > right) right = p.x;
                    if (p.y < top) top = p.y;
                    if (p.y > bottom) bottom = p.y;
                }
            }
        }
        const Rect faceBounds{faceLeft,faceTop,faceRight-faceLeft+1,faceBottom-faceTop+1};
        const Rect selectionBounds{left,top,right-left+1,bottom-top+1};
        const int rows = draw::depthRows(viewport.w,guides || group);
        for (int y=viewport.y; y<endY; y+=rows) {
            draw::beginDepth({viewport.x,y,viewport.w,endY-y < rows ? endY-y : rows},guides || group);
            for (int i=0; i<frame.count; ++i) {
                const Triangle& t = frame.triangles[i];
                const int slot = t.slot();
                const bool marked = highlighted&objectBit(slot);
                const MeshFace& face = geometry.faces[slot][t.face];
                int ink = t.back() ? face.backInk : face.frontInk;
                if (!group && marked && (mode == ObjectMode || (selectedId == t.face+1))) {
                    ink |= draw::SelectedMask;
                }
                const int id = !marked ? 0 : group ? slot+1 : guides ? t.face+1 : 0;
                draw::triangle(t.points,t.depths,ink,id);
            }
            if (guides) draw::faceGuides(viewport,faceBounds,selectedId,hasEdge ? &selectedEdge : nullptr);
            else if (group) draw::objectOutlines(viewport,selectionBounds,scene.active+1);
        }
        draw::bounds(viewport);
        if (!group && left <= right && top <= bottom) draw::selectionOutline(selectionBounds);
    }
    for (int s=0; s<MaxObjects; ++s) {
        const Object& object = scene.objects[s];
        if (!object.used || object.hidden) continue;
        const bool active = highlighted&objectBit(s);
        if (scene.wire || (active && mode == VertexMode)) drawEditOverlay(object,s,scene.wire,active,mode,selected);
    }
    if (gizmoVisible && !scene.hideAxes && scene.active >= 0 && !scene.objects[scene.active].hidden) {
        drawGizmo(scene.objects[scene.active],mode,selected,gizmoAxis,gizmoTool);
    }
    draw::bounds(draw::Screen);
    stats.drawn = frame.count;
    return stats;
}

static bool inTriangle(const Triangle& t, int x, int y) {
    const Projected p{x,y};
    const int a = side(t.points[0],t.points[1],p);
    const int b = side(t.points[1],t.points[2],p);
    const int c = side(t.points[2],t.points[0],p);
    return (a || b || c) && ((a <= 0 && b <= 0 && c <= 0) || (a >= 0 && b >= 0 && c >= 0));
}

static const Triangle* pickTriangle(int x, int y, int slot = -1) {
    const Triangle* nearest = nullptr;
    int best = -1;
    for (int i=0; i<frame.count; ++i) {
        const Triangle& t = frame.triangles[i];
        if ((slot >= 0 && t.slot() != slot) || !inTriangle(t,x,y)) continue;
        const int depth = draw::sampleDepth(t.points,t.depths,x,y);
        if (depth <= best) continue;
        nearest = &t;
        best = depth;
    }
    return nearest;
}

int pickObject(const Scene& scene, int x, int y) {
    if (const Triangle* t = pickTriangle(x,y)) return t->slot();
    int best = 36, slot = -1;
    for (int s=0; s<MaxObjects; ++s) {
        if (!scene.objects[s].used || scene.objects[s].hidden) continue;
        const CameraPoint p = cached(scene.objects[s].position.vec(),false);
        if (p.position.z < Near) continue;
        const int dx = x-p.projected.x, dy = y-p.projected.y;
        if (absInt(dx) >= 6 || absInt(dy) >= 6) continue;
        const int distance = dx*dx+dy*dy;
        if (distance >= best) continue;
        best = distance;
        slot = s;
    }
    return slot;
}

Selection pickMesh(const Scene& scene, Mode mode, int x, int y) {
    Selection result;
    const int slot = scene.active;
    if (slot < 0 || scene.objects[slot].hidden) return result;
    const Object& object = scene.objects[slot];
    if (mode == FaceMode) {
        if (const Triangle* t = pickTriangle(x,y,slot)) return {t->face,-1,-1};
        return result;
    }
    int bestDepth = 0x7FFFFFFF, best = 37;
    const CameraPoint* points = frame.points[slot];
    if (mode == VertexMode) {
        for (int i=0; i<object.vertices; ++i) {
            if (!scene.wire && frame.usedVertices[slot][i] && !frame.frontVertices[slot][i]) continue;
            const CameraPoint& p = points[i];
            if (p.position.z < Near) continue;
            const int dx = x-p.projected.x, dy = y-p.projected.y;
            if (absInt(dx) >= 7 || absInt(dy) >= 7) continue;
            const int d = dx*dx+dy*dy;
            if (d > best || (d == best && p.position.z >= bestDepth)) continue;
            best = d;
            bestDepth = p.position.z;
            result.index = i;
        }
    } else {
        for (int f=0; f<object.faces; ++f) {
            if (!scene.wire && !frame.frontFaces[slot][f]) continue;
            const Face& face = object.polygons[f];
            for (int i=0; i<face.count; ++i) {
                const CameraPoint a = points[face.v[i]], b = points[face.v[(i+1)%face.count]];
                int px, py, qx, qy;
                if (!screenLine(a,b,px,py,qx,qy) || !draw::clipLine(px,py,qx,qy,view.viewport)) continue;
                const int dx = qx-px, dy = qy-py;
                const int len = dx*dx+dy*dy;
                if (!len) continue;
                const int t = clamp(((x-px)*dx+(y-py)*dy)*256/len,0,256);
                const int ex = x-px-(dx*t>>8), ey = y-py-(dy*t>>8);
                const int d = ex*ex+ey*ey, depth = a.position.z+b.position.z;
                if (d > best || (d == best && depth >= bestDepth)) continue;
                best = d;
                bestDepth = depth;
                result = {f,-1,i};
            }
        }
    }
    return result;
}

void centerCursor(const Scene& scene, Mode mode, Selection selection, int& x, int& y) {
    x = view.cx;
    y = view.cy;
    if (scene.active < 0) return;
    const Object& object = scene.objects[scene.active];
    const CameraPoint p = cached(world(object,selectionCenter(object,mode,selection)),false);
    if (p.position.z >= Near) {
        x = p.projected.x;
        y = p.projected.y;
    }
}

void orbit(Camera& camera, int dx, int dy) {
    camera.yaw = (camera.yaw+dx*3)&255;
    camera.pitch = clamp(camera.pitch+dy*3,-59,59);
}

void pan(Camera& camera, int dx, int dy) {
    const int step = clamp(camera.distance/35,10,960);
    const int along = dy*step*sine(camera.pitch)>>12;
    const Vec movement{(dx*step*cosine(camera.yaw)+along*sine(camera.yaw))>>12,
                       (-dx*step*sine(camera.yaw)+along*cosine(camera.yaw))>>12,
                       dy*step*cosine(camera.pitch)>>12};
    camera.target = vertex(add(camera.target.vec(),movement),SceneLimit);
}

void zoom(Camera& camera, int step) {
    camera.distance = clamp(camera.distance-step*(camera.distance/20+6),MinDistance,MaxDistance);
}

int renderBytes() { return sizeof(frame)+sizeof(geometry); }

} // namespace nano
