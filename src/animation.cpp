#include "animation.hpp"

namespace nano {

static int firstAtOrAfter(const Object& object, int frame) {
    int i = 0;
    while (i < object.keyCount && object.keys[i].frame < frame) ++i;
    return i;
}

int findKey(const Object& object, int frame) {
    const int i = firstAtOrAfter(object,frame);
    return i < object.keyCount && object.keys[i].frame == frame ? i : -1;
}

bool hasKeySpace(const Object& object, int frame) {
    return object.keyCount < MaxKeys || findKey(object,frame) >= 0;
}

void setKey(Object& object, int frame, Pose pose) {
    const int i = firstAtOrAfter(object,frame);
    if (i == object.keyCount || object.keys[i].frame != frame) {
        if (object.keyCount == MaxKeys) return;
        for (int j=object.keyCount; j>i; --j) object.keys[j] = object.keys[j-1];
        ++object.keyCount;
    }
    object.keys[i] = {pose,uint8_t(frame)};
}

void removeKey(Object& object, int index) {
    if (index < 0 || index >= object.keyCount) return;
    --object.keyCount;
    for (int i=index; i<object.keyCount; ++i) object.keys[i] = object.keys[i+1];
}

static int blend(int start, int end, int elapsed, int duration, bool angle) {
    int difference = end-start;
    if (angle) difference = ((difference+128)&255)-128;
    const int result = start+difference*elapsed/duration;
    return angle ? result&255 : result;
}

static Vertex interpolate(Vertex a, Vertex b, int elapsed, int duration, bool angle = false) {
    return {int16_t(blend(a.x,b.x,elapsed,duration,angle)),
            int16_t(blend(a.y,b.y,elapsed,duration,angle)),
            int16_t(blend(a.z,b.z,elapsed,duration,angle))};
}

Pose animatedPose(const Object& object, int frame) {
    const int count = object.keyCount;
    if (!count) return object.pose();
    if (count == 1) return object.keys[0].pose;
    const int next = firstAtOrAfter(object,frame);
    if (next < count && object.keys[next].frame == frame) return object.keys[next].pose;
    const Keyframe& a = object.keys[next == 0 ? count-1 : next-1];
    const Keyframe& b = object.keys[next == count ? 0 : next];
    int elapsed = frame-a.frame;
    int duration = b.frame-a.frame;
    if (elapsed < 0) elapsed += AnimationFrames;
    if (duration < 0) duration += AnimationFrames;
    return {interpolate(a.pose.position,b.pose.position,elapsed,duration),
            interpolate(a.pose.angle,b.pose.angle,elapsed,duration,true),
            interpolate(a.pose.scale,b.pose.scale,elapsed,duration)};
}

void animateShowcase(Scene& scene) {
    makeShowcase(scene);
    scene.active = 0;
    constexpr Vertex banks[] = {{0,0,0},{0,13,0},{4,0,0},{0,243,0}};
    constexpr Vec offsets[] = {{0,0,0},{84,-200,190},{0,-355,255},{-84,-200,190}};
    for (Object& object : scene.objects) {
        const Pose base = object.pose();
        for (int i=0; i<4; ++i) {
            const Vec position = add(rotate(base.position.vec(),banks[i]),offsets[i]);
            setKey(object,i*15,{vertex(position,SceneLimit),banks[i],base.scale});
        }
    }
}

} // namespace nano
