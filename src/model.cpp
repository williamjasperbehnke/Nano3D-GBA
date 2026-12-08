#include "model.hpp"

namespace nano {

int objectCount(ObjectMask mask) {
    int count = 0;
    for (; mask; mask &= mask-1) ++count;
    return count;
}

const char* const MeshNames[] = {"CUBE", "PLANE", "PYRAMID", "CYLINDER", "CONE", "SPHERE",
                                  "HULL", "CANOPY", "WING", "ENGINE", "BODY", "RADAR", "LEG",
                                  "DOCK", "HAB", "OPS", "PYLON"};
const char* const ColorNames[] = {"SLATE", "CLAY", "EMBER", "HONEY", "LEAF", "MINT", "JADE", "TEAL",
                                  "ICE", "SKY", "INDIGO", "VIOLET", "PLUM", "ROSE", "SAND", "CHALK"};
const uint8_t Colors[][3] = {
    {117,139,166},{201,104,73},{227,76,78},{235,166,69},{140,175,79},{94,192,112},
    {65,176,141},{51,164,175},{103,208,220},{85,152,222},{111,119,221},
    {155,113,215},{190,103,192},{227,126,163},{202,170,126},{207,215,226}
};

int clamp(int value, int low, int high) {
    return value < low ? low : value > high ? high : value;
}

int sine(int angle) {
    static constexpr int16_t table[] = {
#include "trig.inc"
    };
    const int phase = angle & 255;
    const int offset = phase & 63;
    const int value = table[(phase & 64) ? 64 - offset : offset];
    return (phase & 128) ? -value : value;
}

int cosine(int angle) { return sine(angle + 64); }

Vertex vertex(Vec point, int limit) {
    return {int16_t(clamp(point.x,-limit,limit)),
            int16_t(clamp(point.y,-limit,limit)),
            int16_t(clamp(point.z,-limit,limit))};
}

Vec add(Vec a, Vec b) { return {a.x+b.x, a.y+b.y, a.z+b.z}; }
Vec sub(Vec a, Vec b) { return {a.x-b.x, a.y-b.y, a.z-b.z}; }
Vec cross(Vec a, Vec b) {
    return {a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x};
}

Vec rotate(Vec p, Vertex angle) {
    if (angle.x) {
        const int c = cosine(angle.x), s = sine(angle.x);
        p = {p.x, (p.y*c-p.z*s)>>12, (p.y*s+p.z*c)>>12};
    }
    if (angle.y) {
        const int c = cosine(angle.y), s = sine(angle.y);
        p = {(p.x*c+p.z*s)>>12, p.y, (p.z*c-p.x*s)>>12};
    }
    if (angle.z) {
        const int c = cosine(angle.z), s = sine(angle.z);
        p = {(p.x*c-p.y*s)>>12, (p.x*s+p.y*c)>>12, p.z};
    }
    return p;
}

Vec world(const Object& object, Vec p) {
    p = {p.x*object.scale.x>>8, p.y*object.scale.y>>8, p.z*object.scale.z>>8};
    return add(rotate(p, object.angle), object.position.vec());
}

Vec faceCenter(const Object& object, const Face& face) {
    Vec sum{};
    for (int i=0; i<face.count; ++i) sum = add(sum, object.points[face.v[i]].vec());
    return {sum.x/face.count, sum.y/face.count, sum.z/face.count};
}

bool faceHasEdge(const Face& face, int a, int b) {
    for (int i=0; i<face.count; ++i) {
        const int u = face.v[i], v = face.v[(i+1)%face.count];
        if ((a == u && b == v) || (a == v && b == u)) return true;
    }
    return false;
}

static int magnitude(int value) { return value < 0 ? -value : value; }

int triangulate(const Object& object, const Face& face, uint8_t (&triangles)[2][3]) {
    int start = 0;
    if (face.count == 4) {
        const Vec a = object.points[face.v[0]].vec();
        const Vec b = object.points[face.v[1]].vec();
        const Vec c = object.points[face.v[2]].vec();
        const Vec d = object.points[face.v[3]].vec();
        Vec n = cross(sub(c,a), sub(d,b));
        int axis = magnitude(n.x) > magnitude(n.y) ? 0 : 1;
        if (magnitude(n.z) > magnitude(axis == 0 ? n.x : n.y)) axis = 2;
        const Vec first = cross(sub(b,a), sub(c,a));
        const Vec last = cross(sub(c,a), sub(d,a));
        const int f = axis == 0 ? first.x : axis == 1 ? first.y : first.z;
        const int l = axis == 0 ? last.x : axis == 1 ? last.y : last.z;
        if ((f < 0 && l > 0) || (f > 0 && l < 0)) start = 1;
    }
    for (int i=0; i<3; ++i) triangles[0][i] = face.v[(start+i)%face.count];
    if (face.count == 3) return 1;
    triangles[1][0] = face.v[start];
    triangles[1][1] = face.v[(start+2)&3];
    triangles[1][2] = face.v[(start+3)&3];
    return 2;
}

void pushFace(Object& object, int color, int a, int b, int c, int d) {
    object.polygons[object.faces++] = {uint8_t(d < 0 ? 3 : 4), uint8_t(color),
                                       {uint8_t(a), uint8_t(b), uint8_t(c), uint8_t(d < 0 ? 0 : d)}};
}

void pushPoint(Object& object, Vec point) {
    object.points[object.vertices++] = vertex(point);
}

static void ring(Object& object, int radius, int z, int slices) {
    for (int i=0; i<slices; ++i) {
        const int angle = i*256/slices;
        pushPoint(object, {radius*cosine(angle)>>12, radius*sine(angle)>>12, z});
    }
}

int freeSlot(const Scene& scene) {
    for (int i=0; i<MaxObjects; ++i) if (!scene.objects[i].used) return i;
    return -1;
}

void makePrimitive(Object& object, MeshKind kind) {
    object = {};
    object.used = 1;
    object.kind = kind;
    object.scale = {Unit,Unit,Unit};
    const int palette[] = {7,0,3,8,1,10};
    const int color = palette[kind];
    if (kind == Cube || kind == Plane || kind == Pyramid) {
        const int bottom = kind == Plane ? 0 : -Unit;
        pushPoint(object, {-Unit,-Unit,bottom});
        pushPoint(object, { Unit,-Unit,bottom});
        pushPoint(object, { Unit, Unit,bottom});
        pushPoint(object, {-Unit, Unit,bottom});
        if (kind == Plane) {
            pushFace(object,color,0,1,2,3);
            return;
        }
        pushFace(object,color,3,2,1,0);
        if (kind == Pyramid) {
            pushPoint(object,{0,0,Unit});
            for (int i=0; i<4; ++i) pushFace(object,color,i,(i+1)&3,4);
            return;
        }
        for (int i=0; i<4; ++i) {
            Vec p = object.points[i].vec();
            p.z = Unit;
            pushPoint(object,p);
            const int next = (i+1)&3;
            pushFace(object,color,i,next,next+4,i+4);
        }
        pushFace(object,color,4,5,6,7);
        return;
    }
    constexpr int sides = 8;
    if (kind == Sphere) {
        for (int lat=-32; lat<=32; lat+=32) {
            ring(object, Unit*cosine(lat)>>12, Unit*sine(lat)>>12, sides);
        }
        pushPoint(object,{0,0,-Unit});
        pushPoint(object,{0,0,Unit});
        for (int i=0; i<sides; ++i) {
            const int next = (i+1)%sides;
            pushFace(object,color,next,i,24);
            pushFace(object,color,i,next,next+sides,i+sides);
            pushFace(object,color,i+sides,next+sides,next+2*sides,i+2*sides);
            pushFace(object,color,i+2*sides,next+2*sides,25);
        }
        return;
    }
    ring(object,Unit,-Unit,sides);
    if (kind == Cylinder) ring(object,Unit,Unit,sides);
    const int bottomCenter = object.vertices;
    pushPoint(object,{0,0,-Unit});
    const int topCenter = object.vertices;
    pushPoint(object,{0,0,Unit});
    for (int i=0; i<sides; ++i) {
        const int next = (i+1)%sides;
        pushFace(object,color,next,i,bottomCenter);
        if (kind == Cylinder) {
            pushFace(object,color,i,next,next+sides,i+sides);
            pushFace(object,color,i+sides,next+sides,topCenter);
        } else {
            pushFace(object,color,i,next,topCenter);
        }
    }
}

void newScene(Scene& scene, bool sample) {
    scene = {};
    scene.camera = {{0,0,150},32,24,2250};
    scene.active = -1;
    scene.grid = true;
    if (!sample) return;
    makePrimitive(scene.objects[0], Cube);
    scene.objects[0].position = {-40,-90,Unit};
    scene.objects[0].angle.z = 10;
    scene.objects[0].polygons[5].color = 8;
    makePrimitive(scene.objects[1], Sphere);
    scene.objects[1].position = {680,-350,203};
    scene.objects[1].scale = {205,205,205};
    makePrimitive(scene.objects[2], Cone);
    scene.objects[2].position = {-420,530,202};
    scene.objects[2].scale = {171,171,202};
    scene.active = 0;
}

int selectedVertices(const Object& object, Mode mode, Selection selected, uint8_t (&indices)[4]) {
    if (selected.index < 0 || mode == ObjectMode) return 0;
    if (mode == VertexMode) {
        if (selected.index >= object.vertices) return 0;
        indices[0] = selected.index;
        if (selected.second >= 0 && selected.second < object.vertices &&
            selected.second != selected.index) {
            indices[1] = selected.second;
            return 2;
        }
        return 1;
    }
    if (selected.index >= object.faces) return 0;
    const Face& face = object.polygons[selected.index];
    if (mode == EdgeMode) {
        if (selected.edge < 0 || selected.edge >= face.count) return 0;
        indices[0] = face.v[selected.edge];
        indices[1] = face.v[(selected.edge+1)%face.count];
        return 2;
    }
    for (int i=0; i<face.count; ++i) indices[i] = face.v[i];
    return face.count;
}

Vec selectionCenter(const Object& object, Mode mode, Selection selected) {
    uint8_t indices[4];
    const int count = selectedVertices(object, mode, selected, indices);
    if (!count) return {};
    Vec total{};
    for (int i=0; i<count; ++i) total = add(total, object.points[indices[i]].vec());
    return {total.x/count,total.y/count,total.z/count};
}

static int& component(Vec& p, int axis) {
    if (axis == 0) return p.x;
    if (axis == 1) return p.y;
    return p.z;
}

Pose transformPose(Pose pose, Transform tool, int axis, int amount) {
    if (tool == Move) {
        Vec position = pose.position.vec();
        component(position,axis) += amount;
        pose.position = vertex(position,SceneLimit);
    } else if (tool == Rotate) {
        Vec angle = pose.angle.vec();
        component(angle,axis) = (component(angle,axis)+amount)&255;
        pose.angle = vertex(angle);
    } else {
        Vec scale = pose.scale.vec();
        int& value = component(scale,axis);
        value = clamp(value*clamp(Unit+amount,16,1024)>>8,16,1024);
        pose.scale = vertex(scale);
    }
    return pose;
}

void applyTransform(Object& object, const Object& original, Mode mode, Selection selected,
                    Transform tool, int axis, int amount) {
    object = original;
    if (!amount) return;
    if (mode == ObjectMode) {
        object.setPose(transformPose(original.pose(),tool,axis,amount));
        return;
    }
    uint8_t indices[4];
    const int count = selectedVertices(object,mode,selected,indices);
    const Vec center = selectionCenter(original,mode,selected);
    Vec angle{};
    component(angle,axis) = amount&255;
    for (int i=0; i<count; ++i) {
        Vec point = original.points[indices[i]].vec();
        if (tool == Move) {
            component(point,axis) += amount;
        } else {
            point = sub(point,center);
            if (tool == Rotate) point = rotate(point,vertex(angle));
            else component(point,axis) = component(point,axis)*clamp(Unit+amount,16,1024)>>8;
            point = add(center,point);
        }
        object.points[indices[i]] = vertex(point);
    }
}

bool extrude(Object& object, Selection& selected) {
    Face& cap = object.polygons[selected.index];
    const int count = cap.count;
    if (object.vertices+count > MaxVertices || object.faces+count > MaxFaces) return false;
    const Face bottom = cap;
    const Vec origin = object.points[cap.v[0]].vec();
    Vec normal{};
    for (int i=1; i+1<count; ++i) {
        normal = add(normal,cross(sub(object.points[cap.v[i]].vec(),origin),
                                  sub(object.points[cap.v[i+1]].vec(),origin)));
    }
    int length = magnitude(normal.x);
    if (magnitude(normal.y) > length) length = magnitude(normal.y);
    if (magnitude(normal.z) > length) length = magnitude(normal.z);
    if (!length) return false;
    while (length > 32767) {
        length >>= 1;
        normal = {normal.x>>1,normal.y>>1,normal.z>>1};
    }
    const Vec offset = {normal.x*128/length,normal.y*128/length,normal.z*128/length};
    for (int i=0; i<count; ++i) {
        const Vec top = add(object.points[bottom.v[i]].vec(),offset);
        if (magnitude(top.x) > CoordinateLimit || magnitude(top.y) > CoordinateLimit ||
            magnitude(top.z) > CoordinateLimit) return false;
    }
    bool shared[4]{};
    for (int f=0; f<object.faces; ++f) {
        if (f == selected.index) continue;
        const Face& adjacent = object.polygons[f];
        for (int i=0; i<adjacent.count; ++i) {
            const int a = adjacent.v[i], b = adjacent.v[(i+1)%adjacent.count];
            for (int k=0; k<count; ++k) {
                const int c = bottom.v[k], d = bottom.v[(k+1)%count];
                if ((a == c && b == d) || (a == d && b == c)) shared[k] = true;
            }
        }
    }
    bool isolated = true;
    for (int i=0; i<count; ++i) isolated &= !shared[i];
    if (isolated && object.faces+count+1 > MaxFaces) return false;
    for (int i=0; i<count; ++i) {
        cap.v[i] = object.vertices;
        pushPoint(object,add(object.points[bottom.v[i]].vec(),offset));
    }
    for (int i=0; i<count; ++i) {
        const int next = (i+1)%count;
        pushFace(object,cap.color,bottom.v[i],bottom.v[next],cap.v[next],cap.v[i]);
    }
    if (isolated) {
        pushFace(object,cap.color,bottom.v[count-1],bottom.v[count-2],bottom.v[count-3],
                 count == 4 ? bottom.v[0] : -1);
    }
    return true;
}

bool subdivide(Object& object, Selection& selected) {
    const Face original = object.polygons[selected.index];
    if (object.vertices == MaxVertices || object.faces+original.count-1 > MaxFaces) return false;
    const int center = object.vertices;
    pushPoint(object,faceCenter(object,original));
    object.polygons[selected.index] = {3,original.color,
                                        {original.v[0],original.v[1],uint8_t(center),0}};
    for (int i=1; i<original.count; ++i) {
        pushFace(object,original.color,original.v[i],original.v[(i+1)%original.count],center);
    }
    return true;
}

static void removePoint(Object& object, int index, int replacement) {
    int write = 0;
    for (int i=0; i<object.faces; ++i) {
        const Face from = object.polygons[i];
        Face to{0,from.color,{}};
        bool discard = false;
        for (int j=0; j<from.count; ++j) {
            int v = from.v[j];
            if (v == index) {
                if (replacement < 0) {
                    discard = true;
                    break;
                }
                v = replacement;
            }
            if (v > index) --v;
            bool duplicate = false;
            for (int k=0; k<to.count; ++k) duplicate |= to.v[k] == v;
            if (!duplicate) to.v[to.count++] = v;
        }
        if (!discard && to.count >= 3) object.polygons[write++] = to;
    }
    object.faces = write;
    --object.vertices;
    for (int i=index; i<object.vertices; ++i) object.points[i] = object.points[i+1];
}

void merge(Object& object, Selection& selected) {
    const Vec midpoint = selectionCenter(object,VertexMode,selected);
    const int keep = selected.index, remove = selected.second;
    object.points[keep] = vertex(midpoint);
    removePoint(object,remove,keep);
    selected = {keep-(remove < keep),-1,-1};
}

void eraseGeometry(Object& object, Mode mode, Selection& selected) {
    if (mode == VertexMode) {
        const int a = selected.index, b = selected.second;
        if (b < 0) removePoint(object,a,-1);
        else {
            removePoint(object,a > b ? a : b,-1);
            removePoint(object,a > b ? b : a,-1);
        }
    } else {
        uint8_t edge[4];
        if (!selectedVertices(object,mode,selected,edge)) return;
        int write = 0;
        for (int f=0; f<object.faces; ++f) {
            const Face face = object.polygons[f];
            const bool remove = mode == EdgeMode ? faceHasEdge(face,edge[0],edge[1]) : f == selected.index;
            if (!remove) object.polygons[write++] = face;
        }
        object.faces = write;
    }
    selected = {};
}

} // namespace nano
