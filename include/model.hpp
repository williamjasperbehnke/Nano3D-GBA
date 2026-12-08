#pragma once

#include <cstdint>

namespace nano {

constexpr int MaxObjects = 6;
constexpr int MaxVertices = 96;
constexpr int MaxFaces = 144;
constexpr int MaxKeys = 8;
constexpr int AnimationFrames = 60;
constexpr int AnimationTicksPerFrame = 4;
constexpr int Unit = 256;
constexpr int CoordinateLimit = 8191;
constexpr int SceneLimit = 16383;
constexpr int MinDistance = 320;
constexpr int MaxDistance = 64*Unit;
constexpr int LegacyMaxDistance = 32760;
constexpr int TrigUnit = 4096;

using ObjectMask = uint8_t;
constexpr ObjectMask objectBit(int slot) { return slot < 0 ? 0 : 1u << slot; }
int objectCount(ObjectMask mask);

struct Vec {
    int x, y, z;
};

struct Vertex {
    int16_t x, y, z;
    Vec vec() const { return {x, y, z}; }
};

struct Face {
    uint8_t count, color, v[4];
};

enum MeshKind : uint8_t {
    Cube, Plane, Pyramid, Cylinder, Cone, Sphere, PrimitiveCount,
    Hull = PrimitiveCount, Canopy, Wing, Engine, Chassis, Radar, Leg,
    DockRing, Habitat, Operations, Pylons, MeshKindCount
};
enum Mode : uint8_t { ObjectMode, VertexMode, EdgeMode, FaceMode };
enum Transform : uint8_t { Move, Rotate, Scale };

struct Pose {
    Vertex position, angle, scale;
};

struct Keyframe {
    Pose pose;
    uint8_t frame;
};

struct Object {
    uint8_t used, kind, vertices, faces;
    bool hidden;
    uint8_t keyCount;
    Vertex position;
    Vertex angle;
    Vertex scale;
    Vertex points[MaxVertices];
    Face polygons[MaxFaces];
    Keyframe keys[MaxKeys];

    Pose pose() const { return {position, angle, scale}; }
    void setPose(Pose p) { position = p.position; angle = p.angle; scale = p.scale; }
};

struct Camera {
    Vertex target;
    int16_t yaw, pitch, distance;
};

struct Scene {
    Object objects[MaxObjects];
    Camera camera;
    int8_t active;
    bool orthographic, wire, grid, hideAxes;
};

struct Selection {
    int index = -1;
    int second = -1;
    int edge = -1;
};

extern const char* const MeshNames[MeshKindCount];
extern const char* const ColorNames[16];
extern const uint8_t Colors[16][3];

int clamp(int value, int low, int high);
int sine(int angle);
int cosine(int angle);
Vertex vertex(Vec point, int limit = CoordinateLimit);
Vec add(Vec a, Vec b);
Vec sub(Vec a, Vec b);
Vec cross(Vec a, Vec b);
Vec rotate(Vec point, Vertex angle);
Vec world(const Object& object, Vec local);
Vec faceCenter(const Object& object, const Face& face);
bool faceHasEdge(const Face& face, int a, int b);
int triangulate(const Object& object, const Face& face, uint8_t (&triangles)[2][3]);
int freeSlot(const Scene& scene);
void pushPoint(Object& object, Vec point);
void pushFace(Object& object, int color, int a, int b, int c, int d = -1);
void makePrimitive(Object& object, MeshKind kind);
void newScene(Scene& scene, bool sample);
void makeShowcase(Scene& scene);
void makeWalker(Scene& scene);
void makeDeepSpaceNine(Scene& scene);
int selectedVertices(const Object& object, Mode mode, Selection selected, uint8_t (&indices)[4]);
Vec selectionCenter(const Object& object, Mode mode, Selection selected);
Pose transformPose(Pose original, Transform tool, int axis, int amount);
void applyTransform(Object& object, const Object& original, Mode mode, Selection selected,
                    Transform tool, int axis, int amount);
bool extrude(Object& object, Selection& selected);
bool subdivide(Object& object, Selection& selected);
void merge(Object& object, Selection& selected);
void eraseGeometry(Object& object, Mode mode, Selection& selected);

} // namespace nano
