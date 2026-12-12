#include "animation.hpp"

namespace nano {

namespace {

enum Paint : uint8_t { Slate = 0, Ember = 2, Honey = 3, Teal = 7,
                       Ice = 8, Sky = 9, Indigo = 10, Chalk = 15 };

struct Section {
    int y, z, width, height;
};

void initPart(Object& object, MeshKind kind, int x = 0) {
    object.used = 1;
    object.kind = kind;
    object.position.x = x;
    object.scale = {Unit,Unit,Unit};
}

template<int N>
void loft(Object& object, const Section (&sections)[N], const uint8_t (&skin)[N-1][8],
          Paint front, Paint rear) {
    constexpr int sides = 8;
    const int base = object.vertices;
    for (Section profile : sections) {
        for (int corner=0; corner<sides; ++corner) {
            const int angle = 16+corner*32;
            pushPoint(object,{profile.width*sine(angle)>>12,profile.y,
                              profile.z+(profile.height*cosine(angle)>>12)});
        }
    }
    for (int ring=0; ring<N-1; ++ring) {
        for (int i=0; i<sides; ++i) {
            const int a = base+ring*sides+i;
            const int b = base+ring*sides+(i+1)%sides;
            pushFace(object,skin[ring][i],a,b,b+sides,a+sides);
        }
    }
    const int last = base+(N-1)*sides;
    // Three quads cap each octagon without adding a hub vertex.
    pushFace(object,front,base+3,base+2,base+1,base);
    pushFace(object,front,base+7,base+6,base+5,base+4);
    pushFace(object,front,base,base+7,base+4,base+3);
    pushFace(object,rear,last,last+1,last+2,last+3);
    pushFace(object,rear,last+4,last+5,last+6,last+7);
    pushFace(object,rear,last+3,last+4,last+7,last);
}

void makeHull(Object& object) {
    initPart(object,Hull);
    constexpr Section sections[] = {
        {-972,233,34,25},{-754,231,101,51},{-392,237,181,88},{-118,242,237,121},
        {184,247,232,124},{446,245,198,103},{709,236,126,72}
    };
    constexpr uint8_t skin[][8] = {
        {Chalk,Honey,Slate,Slate,Slate,Slate,Honey,Chalk},
        {Chalk,Chalk,Teal,Slate,Slate,Teal,Chalk,Chalk},
        {Chalk,Sky,Slate,Slate,Slate,Slate,Sky,Chalk},
        {Chalk,Chalk,Slate,Teal,Teal,Slate,Chalk,Chalk},
        {Chalk,Teal,Slate,Slate,Slate,Slate,Teal,Chalk},
        {Slate,Indigo,Slate,Teal,Teal,Slate,Indigo,Slate}
    };
    loft(object,sections,skin,Honey,Slate);
}

void makeCanopy(Object& object) {
    initPart(object,Canopy);
    constexpr Section sections[] = {
        {-459,296,32,25},{-309,337,97,78},{-99,379,123,112},{92,390,126,104},
        {245,366,103,75},{364,326,61,30}
    };
    constexpr uint8_t skin[][8] = {
        {Teal,Slate,Slate,Slate,Slate,Slate,Slate,Teal},
        {Ice,Teal,Indigo,Slate,Slate,Indigo,Teal,Ice},
        {Sky,Indigo,Indigo,Slate,Slate,Indigo,Indigo,Sky},
        {Sky,Teal,Indigo,Slate,Slate,Indigo,Teal,Sky},
        {Slate,Chalk,Slate,Slate,Slate,Slate,Chalk,Slate}
    };
    loft(object,sections,skin,Slate,Teal);
}

void wingFace(Object& object, int facing, int color, int a, int b, int c, int d) {
    if (facing > 0) pushFace(object,color,a,b,c,d);
    else pushFace(object,color,d,c,b,a);
}

void makeWing(Object& object, int facing) {
    initPart(object,Wing);
    struct WingSection { int x, front, ridge, rear, z, rise; };
    constexpr WingSection sections[] = {
        {151,-339,8,490,225,66},{342,-220,123,520,235,54},
        {572,-91,192,580,256,40},{791,87,270,526,282,31},
        {919,189,283,405,304,18},{977,243,286,322,315,9}
    };
    constexpr uint8_t panels[][4] = {
        {Chalk,Indigo,Slate,Slate},{Sky,Indigo,Slate,Teal},{Sky,Sky,Indigo,Slate},
        {Honey,Honey,Slate,Honey},{Chalk,Ember,Slate,Ember}
    };
    for (WingSection section : sections) {
        const int x = section.x*facing;
        pushPoint(object,{x,section.front,section.z});
        pushPoint(object,{x,section.ridge,section.z+section.rise});
        pushPoint(object,{x,section.rear,section.z-9});
        pushPoint(object,{x,section.ridge,section.z-section.rise/2});
    }
    constexpr int count = sizeof(sections)/sizeof(sections[0]);
    for (int ring=0; ring<count-1; ++ring) {
        for (int i=0; i<4; ++i) {
            const int a = ring*4+i, b = ring*4+(i+1)%4;
            wingFace(object,facing,panels[ring][i],a,a+4,b+4,b);
        }
    }
    wingFace(object,facing,Slate,0,1,2,3);
    const int tip = (count-1)*4;
    wingFace(object,facing,Ember,tip+3,tip+2,tip+1,tip);

    // The tail fin leans away from the cockpit and shares the wing's paint scheme.
    const int fin = object.vertices;
    for (int side=0; side<2; ++side) {
        const int thickness = side*41;
        pushPoint(object,{(526+thickness)*facing,271,265});
        pushPoint(object,{(641+thickness)*facing,578,264});
        pushPoint(object,{(735+thickness)*facing,591,485});
        pushPoint(object,{(716+thickness)*facing,508,512});
    }
    wingFace(object,facing,Indigo,fin,fin+1,fin+2,fin+3);
    wingFace(object,facing,Sky,fin+7,fin+6,fin+5,fin+4);
    constexpr uint8_t trim[] = {Slate,Teal,Honey,Chalk};
    for (int i=0; i<4; ++i) {
        const int a = fin+i, b = fin+(i+1)%4;
        wingFace(object,facing,trim[i],b,a,a+4,b+4);
    }
}

void makeEngine(Object& object, int x) {
    initPart(object,Engine,x);
    constexpr Section sections[] = {
        {-75,186,44,49},{107,181,107,99},{418,175,116,107},{636,171,108,102},
        {765,169,124,115},{787,169,79,72},{720,169,64,58}
    };
    constexpr uint8_t skin[][8] = {
        {Teal,Slate,Slate,Slate,Slate,Slate,Slate,Teal},
        {Chalk,Indigo,Teal,Slate,Slate,Teal,Indigo,Chalk},
        {Slate,Sky,Slate,Slate,Slate,Slate,Sky,Slate},
        {Honey,Slate,Honey,Slate,Honey,Slate,Honey,Slate},
        {Slate,Indigo,Slate,Indigo,Slate,Indigo,Slate,Indigo},
        {Teal,Ice,Teal,Ice,Teal,Ice,Teal,Ice}
    };
    loft(object,sections,skin,Slate,Ice);
}

} // namespace

void makeShowcase(Scene& scene) {
    newScene(scene,false);
    scene.camera = {{0,-74,252},24,26,2200};
    scene.grid = false;
    scene.hideAxes = true;
    makeHull(scene.objects[0]);
    makeCanopy(scene.objects[1]);
    makeWing(scene.objects[2],-1);
    makeWing(scene.objects[3],1);
    makeEngine(scene.objects[4],-295);
    makeEngine(scene.objects[5],295);
    addAsterFlight(scene);
}

} // namespace nano
