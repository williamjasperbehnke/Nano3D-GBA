#include <tonc.h>

#include "projects.hpp"
#include "save.hpp"

namespace nano {

constexpr unsigned BankSize = 8192;
constexpr int Banks = ProjectSlots+1;
constexpr unsigned HeaderSize = 20;
constexpr unsigned FormatVersion = 3;
constexpr unsigned HiddenBit = 128;
constexpr unsigned MaxPayload = 16 + MaxObjects*(22 + MaxVertices*6 + MaxFaces*4 + 1 + MaxKeys*19);
constexpr uint32_t ProjectMagic = 0x5044334E; // N3DP
static_assert(MaxPayload + HeaderSize <= BankSize && Banks*BankSize == 32768 && MaxVertices <= 128);
static EWRAM_BSS uint8_t buffer[MaxPayload];
static EWRAM_BSS Scene pending;

extern "C" const char SaveType[] __attribute__((used)) = "SRAM_V113";
static volatile uint8_t* const sram = reinterpret_cast<volatile uint8_t*>(0x0E000000);

struct Writer {
    unsigned size = 0;
    void byte(unsigned value) { buffer[size++] = value; }
    void half(int value) { byte(value); byte(uint16_t(value)>>8); }
    void packed(uint32_t value) {
        for (int shift=0; shift<32; shift+=8) byte(value>>shift);
    }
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
    uint32_t packed() {
        uint32_t value = 0;
        for (int shift=0; shift<32; shift+=8) value |= uint32_t(byte())<<shift;
        return value;
    }
    Vertex point() { return {int16_t(half()),int16_t(half()),int16_t(half())}; }
};

struct Record {
    uint32_t sequence = 0;
    unsigned offset = 0, size = 0;
    int project = 0;
};

struct Directory {
    Record records[Banks];
};

struct CrcTable {
    uint32_t values[256]{};
    constexpr CrcTable() {
        for (unsigned i=0; i<256; ++i) {
            uint32_t value = i;
            for (int bit=0; bit<8; ++bit) value = (value>>1) ^ (0xEDB88320u & (0u-(value&1)));
            values[i] = value;
        }
    }
};

static constexpr CrcTable crcTable;

static IWRAM_CODE uint32_t hashBytes(uint32_t hash, const volatile uint8_t* data, unsigned size) {
    while (size--) hash = (hash>>8)^crcTable.values[(hash ^ *data++)&255];
    return hash;
}

static uint32_t checksum(unsigned offset, const volatile uint8_t* data, unsigned size) {
    const uint32_t hash = hashBytes(0xFFFFFFFF,sram+offset+4,12);
    return ~hashBytes(hash,data,size);
}

static uint32_t word(unsigned offset) {
    uint32_t value = 0;
    for (unsigned i=0; i<4; ++i) value |= uint32_t(sram[offset+i])<<(i*8);
    return value;
}

static void putWord(unsigned offset, uint32_t value) {
    for (unsigned i=0; i<4; ++i) sram[offset+i] = value>>(8*i);
}

static Record check(unsigned offset) {
    if (word(offset) != ProjectMagic) return {};
    const unsigned size = word(offset+12);
    const uint32_t format = word(offset+4);
    const unsigned version = format&65535;
    const unsigned project = format>>24;
    if (version != FormatVersion || ((format>>16)&255) != HeaderSize || !project || project > ProjectSlots ||
        size < 16 || size > MaxPayload ||
        checksum(offset,sram+offset+HeaderSize,size) != word(offset+16)) return {};
    return {word(offset+8),offset,size,int(project)-1};
}

static bool newer(uint32_t a, uint32_t b) { return a != b && (a-b) < 0x80000000u; }

static int newest(const Directory& directory, int project = -1) {
    int best = -1;
    for (int i=0; i<Banks; ++i) {
        const Record& record = directory.records[i];
        if (!record.size || (project >= 0 && record.project != project)) continue;
        if (best < 0 || newer(record.sequence,directory.records[best].sequence)) best = i;
    }
    return best;
}

static Directory scan() {
    Directory directory{};
    for (int i=0; i<Banks; ++i) directory.records[i] = check(i*BankSize);
    return directory;
}

static bool within(Vertex p, int low, int high) {
    return p.x >= low && p.x <= high && p.y >= low && p.y <= high && p.z >= low && p.z <= high;
}

static bool validPose(Pose pose) {
    return within(pose.position,-SceneLimit,SceneLimit) && within(pose.angle,0,255) &&
           within(pose.scale,16,1024);
}

static bool decode(Record record) {
    for (unsigned i=0; i<record.size; ++i) buffer[i] = sram[record.offset+HeaderSize+i];
    Reader r{record.size};
    pending = {};
    pending.camera.target = r.point();
    pending.camera.yaw = r.half();
    pending.camera.pitch = r.half();
    pending.camera.distance = r.half();
    const int active = r.byte(), flags = r.byte(), count = r.byte(), reserved = r.byte();
    if ((active >= MaxObjects && active != 255) || count > MaxObjects || flags > 15 || reserved ||
        !within(pending.camera.target,-SceneLimit,SceneLimit) || pending.camera.yaw < 0 || pending.camera.yaw > 255 ||
        pending.camera.pitch < -59 || pending.camera.pitch > 59 ||
        pending.camera.distance < MinDistance || pending.camera.distance > MaxDistance) return false;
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
            const uint32_t bits = r.packed();
            for (int j=0; j<4; ++j) face.v[j] = (bits>>(j*7))&127;
            face.count = face.v[3] == face.v[2] ? 3 : 4;
            face.color = bits>>28;
            for (int j=0; j<face.count; ++j) {
                if (face.v[j] >= vertices) return false;
                for (int k=0; k<j; ++k) if (face.v[k] == face.v[j]) return false;
            }
        }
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
    if (!r.valid || r.offset != r.size ||
        (pending.active >= 0 && !pending.objects[pending.active].used)) return false;
    return true;
}

static Record findDecodable(Directory directory, int project = -1) {
    for (int index = newest(directory,project); index >= 0; index = newest(directory,project)) {
        const Record record = directory.records[index];
        if (decode(record)) return record;
        directory.records[index] = {};
    }
    return {};
}

unsigned previewProjects(void (*drawProject)(int,Scene*)) {
    const Directory directory = scan();
    unsigned mask = 0;
    for (int project=0; project<ProjectSlots; ++project) {
        const bool found = findDecodable(directory,project).size != 0;
        if (found) mask |= 1u<<project;
        drawProject(project,found ? &pending : nullptr);
    }
    return mask;
}

void previewBundledProjects(void (*drawProject)(int,Scene*)) {
    for (int project=0; project<BundledProjectCount; ++project) {
        BundledProjects[project].open(pending);
        drawProject(project,&pending);
    }
}

bool loadScene(Scene& scene, int project) {
    if (!findDecodable(scan(),project).size) return false;
    scene = pending;
    return true;
}

bool loadLatestScene(Scene& scene, int& project) {
    const Record record = findDecodable(scan());
    if (!record.size) return false;
    scene = pending;
    project = record.project;
    return true;
}

static bool writeRecord(unsigned offset, int project, uint32_t sequence, unsigned size) {
    const uint32_t format = ((project+1)<<24)|(HeaderSize<<16)|FormatVersion;
    putWord(offset,0);
    putWord(offset+4,format);
    putWord(offset+8,sequence);
    putWord(offset+12,size);
    const uint32_t hash = checksum(offset,buffer,size);
    putWord(offset+16,hash);
    for (unsigned i=0; i<size; ++i) sram[offset+HeaderSize+i] = buffer[i];
    if (word(offset+4) != format || word(offset+8) != sequence || word(offset+12) != size ||
        word(offset+16) != hash || checksum(offset,sram+offset+HeaderSize,size) != hash) return false;
    putWord(offset,ProjectMagic);
    return word(offset) == ProjectMagic;
}

static int spareBank(const Directory& directory) {
    unsigned live = 0;
    for (int project=0; project<ProjectSlots; ++project) live |= objectBit(newest(directory,project));
    int oldest = -1;
    for (int i=0; i<Banks; ++i) {
        if (live&objectBit(i)) continue;
        if (!directory.records[i].size) return i;
        if (oldest < 0 || newer(directory.records[oldest].sequence,directory.records[i].sequence)) oldest = i;
    }
    return oldest;
}

static unsigned encode(const Scene& scene) {
    Writer w;
    w.point(scene.camera.target);
    w.half(scene.camera.yaw);
    w.half(scene.camera.pitch);
    w.half(scene.camera.distance);
    w.byte(scene.active);
    w.byte(scene.orthographic | (scene.wire<<1) | (scene.grid<<2) | (scene.hideAxes<<3));
    int count = 0;
    for (const Object& object : scene.objects) count += object.used;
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
            // The fourth index repeats the third for triangles. A real quad
            // always has four distinct indices.
            const uint32_t fourth = face.v[face.count == 3 ? 2 : 3];
            w.packed((uint32_t(face.color)<<28)|(fourth<<21)|
                     (uint32_t(face.v[2])<<14)|(uint32_t(face.v[1])<<7)|face.v[0]);
        }
        w.byte(object.keyCount);
        for (int k=0; k<object.keyCount; ++k) {
            const Keyframe& key = object.keys[k];
            w.byte(key.frame);
            w.point(key.pose.position);
            w.point(key.pose.angle);
            w.point(key.pose.scale);
        }
    }
    return w.size;
}

bool saveScene(const Scene& scene, int project) {
    asm volatile("" : : "r"(SaveType));
    if (project < 0 || project >= ProjectSlots) return false;
    const Directory directory = scan();
    const int latest = newest(directory);
    const uint32_t sequence = latest < 0 ? 1 : directory.records[latest].sequence+1;
    const int bank = spareBank(directory);
    return bank >= 0 && writeRecord(bank*BankSize,project,sequence,encode(scene));
}

} // namespace nano
