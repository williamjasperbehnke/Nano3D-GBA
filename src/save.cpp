#include <tonc.h>

#include "save.hpp"

namespace nano {

constexpr unsigned SlotSize = 16384;
constexpr unsigned HeaderSize = 20;
constexpr unsigned BaseVersion = 1;
constexpr unsigned AnimationVersion = 2;
constexpr unsigned HiddenBit = 128;
constexpr unsigned MaxPayload = 16 + MaxObjects*(22 + MaxVertices*6 + MaxFaces*6 + 1 + MaxKeys*19);
constexpr uint32_t Magic = 0x5344334E;
static_assert(MaxPayload + HeaderSize <= SlotSize);
static EWRAM_BSS uint8_t buffer[MaxPayload];
static EWRAM_BSS Scene pending;

extern "C" const char SaveType[] __attribute__((used)) = "SRAM_V113";
static volatile uint8_t* const sram = reinterpret_cast<volatile uint8_t*>(0x0E000000);

struct Writer {
    unsigned size = 0;
    void byte(int value) { buffer[size++] = value; }
    void half(int value) { byte(value); byte(uint16_t(value)>>8); }
    void point(Vertex p) { half(p.x); half(p.y); half(p.z); }
};

struct Reader {
    unsigned size, offset = 0;
    bool valid = true;
    unsigned byte() {
        if (offset == size) {
            valid = false;
            return 0;
        }
        return buffer[offset++];
    }
    int half() {
        const unsigned low = byte();
        return int16_t(low | (byte()<<8));
    }
    Vertex point() { return {int16_t(half()),int16_t(half()),int16_t(half())}; }
};

struct Slot {
    uint32_t sequence = 0;
    unsigned size = 0, version = 0;
};

static uint32_t crc(const volatile uint8_t* data, unsigned size) {
    uint32_t hash = 0xFFFFFFFF;
    while (size--) {
        hash ^= *data++;
        for (int bit=0; bit<8; ++bit) hash = (hash>>1) ^ (0xEDB88320u & (0u-(hash&1)));
    }
    return ~hash;
}

static uint32_t word(unsigned offset) {
    uint32_t value = 0;
    for (unsigned i=0; i<4; ++i) value |= uint32_t(sram[offset+i])<<(i*8);
    return value;
}

static void putWord(unsigned offset, uint32_t value) {
    for (unsigned i=0; i<4; ++i) sram[offset+i] = value>>(8*i);
}

static Slot check(unsigned offset) {
    const unsigned size = word(offset+12);
    const uint32_t format = word(offset+4);
    const unsigned version = format&65535;
    if (word(offset) != Magic || (format>>16) != HeaderSize ||
        (version != BaseVersion && version != AnimationVersion) ||
        size < 16 || size > MaxPayload || crc(sram+offset+HeaderSize,size) != word(offset+16)) return {};
    return {word(offset+8),size,version};
}

static bool newer(uint32_t a, uint32_t b) { return a != b && (a-b) < 0x80000000u; }

static bool within(Vertex p, int low, int high) {
    return p.x >= low && p.x <= high && p.y >= low && p.y <= high && p.z >= low && p.z <= high;
}

static bool validPose(Pose pose) {
    return within(pose.position,-SceneLimit,SceneLimit) && within(pose.angle,0,255) &&
           within(pose.scale,16,1024);
}

static bool decode(unsigned offset, Slot slot, Scene& scene) {
    if (!slot.size) return false;
    for (unsigned i=0; i<slot.size; ++i) buffer[i] = sram[offset+HeaderSize+i];
    Reader r{slot.size};
    pending = {};
    pending.camera.target = r.point();
    pending.camera.yaw = r.half();
    pending.camera.pitch = r.half();
    pending.camera.distance = r.half();
    const int active = r.byte(), flags = r.byte(), count = r.byte(), reserved = r.byte();
    if ((active >= MaxObjects && active != 255) || count > MaxObjects || flags > 15 || reserved ||
        !within(pending.camera.target,-SceneLimit,SceneLimit) || pending.camera.yaw < 0 || pending.camera.yaw > 255 ||
        pending.camera.pitch < -59 || pending.camera.pitch > 59 ||
        pending.camera.distance < MinDistance || pending.camera.distance > LegacyMaxDistance) return false;
    if (pending.camera.distance > MaxDistance) pending.camera.distance = MaxDistance;
    pending.active = active == 255 ? -1 : active;
    pending.orthographic = flags&1;
    pending.wire = flags&2;
    pending.grid = flags&4;
    pending.hideAxes = flags&8;
    for (int i=0; i<count; ++i) {
        const unsigned slotFlags = r.byte(), kind = r.byte(), vertices = r.byte(), faces = r.byte();
        const unsigned index = slotFlags&~HiddenBit;
        if (index >= MaxObjects || kind >= MeshKindCount || vertices > MaxVertices ||
            faces > MaxFaces || pending.objects[index].used) return false;
        Object& object = pending.objects[index];
        object.used = 1;
        object.hidden = slotFlags&HiddenBit;
        object.kind = kind;
        object.vertices = vertices;
        object.faces = faces;
        object.position = r.point();
        object.angle = r.point();
        object.scale = r.point();
        if (!validPose(object.pose())) return false;
        for (unsigned v=0; v<vertices; ++v) {
            object.points[v] = r.point();
            if (!within(object.points[v],-CoordinateLimit,CoordinateLimit)) return false;
        }
        for (unsigned f=0; f<faces; ++f) {
            Face& face = object.polygons[f];
            face.count = r.byte();
            face.color = r.byte();
            if ((face.count != 3 && face.count != 4) || face.color >= 16) return false;
            for (int j=0; j<face.count; ++j) {
                face.v[j] = r.byte();
                if (face.v[j] >= vertices) return false;
                for (int k=0; k<j; ++k) if (face.v[k] == face.v[j]) return false;
            }
        }
        if (slot.version == AnimationVersion) {
            const unsigned keys = r.byte();
            if (keys > MaxKeys) return false;
            object.keyCount = keys;
            int previous = -1;
            for (unsigned k=0; k<keys; ++k) {
                const int frame = r.byte();
                const Pose pose{r.point(),r.point(),r.point()};
                if (frame <= previous || frame >= AnimationFrames || !validPose(pose)) return false;
                object.keys[k] = {pose,uint8_t(frame)};
                previous = frame;
            }
        }
    }
    if (!r.valid || r.offset != r.size ||
        (pending.active >= 0 && !pending.objects[pending.active].used)) return false;
    scene = pending;
    return true;
}

bool loadScene(Scene& scene) {
    const Slot a = check(0), b = check(SlotSize);
    if (b.size && (!a.size || newer(b.sequence,a.sequence))) {
        return decode(SlotSize,b,scene) || decode(0,a,scene);
    }
    return decode(0,a,scene) || decode(SlotSize,b,scene);
}

bool saveScene(const Scene& scene) {
    asm volatile("" : : "r"(SaveType));
    Writer w;
    w.point(scene.camera.target);
    w.half(scene.camera.yaw);
    w.half(scene.camera.pitch);
    w.half(scene.camera.distance);
    w.byte(scene.active);
    w.byte(scene.orthographic | (scene.wire<<1) | (scene.grid<<2) | (scene.hideAxes<<3));
    int count = 0;
    unsigned version = BaseVersion;
    for (const Object& object : scene.objects) {
        count += object.used;
        if (object.used && object.keyCount) version = AnimationVersion;
    }
    w.byte(count);
    w.byte(0);
    for (int i=0; i<MaxObjects; ++i) {
        const Object& object = scene.objects[i];
        if (!object.used) continue;
        w.byte(i | (object.hidden ? HiddenBit : 0));
        w.byte(object.kind);
        w.byte(object.vertices);
        w.byte(object.faces);
        w.point(object.position);
        w.point(object.angle);
        w.point(object.scale);
        for (int v=0; v<object.vertices; ++v) w.point(object.points[v]);
        for (int f=0; f<object.faces; ++f) {
            const Face& face = object.polygons[f];
            w.byte(face.count);
            w.byte(face.color);
            for (int j=0; j<face.count; ++j) w.byte(face.v[j]);
        }
        if (version == AnimationVersion) {
            w.byte(object.keyCount);
            for (int k=0; k<object.keyCount; ++k) {
                const Keyframe& key = object.keys[k];
                w.byte(key.frame);
                w.point(key.pose.position);
                w.point(key.pose.angle);
                w.point(key.pose.scale);
            }
        }
    }
    const Slot a = check(0), b = check(SlotSize);
    const bool useB = a.size && (!b.size || !newer(b.sequence,a.sequence));
    const int offset = useB ? SlotSize : 0;
    const uint32_t sequence = 1+(useB ? a.sequence : b.sequence);
    putWord(offset,0);
    putWord(offset+4,(HeaderSize<<16)|version);
    putWord(offset+8,sequence);
    putWord(offset+12,w.size);
    const uint32_t checksum = crc(buffer,w.size);
    putWord(offset+16,checksum);
    for (unsigned i=0; i<w.size; ++i) sram[offset+HeaderSize+i] = buffer[i];
    if (crc(sram+offset+HeaderSize,w.size) != checksum) return false;
    putWord(offset,Magic);
    return check(offset).size == w.size;
}

} // namespace nano
