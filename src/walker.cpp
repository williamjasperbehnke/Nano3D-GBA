#include "model.hpp"

namespace nano {

namespace {

enum Paint : uint8_t { Slate=0, Clay=1, Ember=2, Honey=3, Mint=5, Jade=6,
                       Teal=7, Ice=8, Sky=9, Indigo=10, Sand=14, Chalk=15 };

struct Section {
    Vec center;
    int width, depth, chamfer;
};

struct Panels {
    Paint front, side, corner, back;
};

enum Direction { Vertical, Longitudinal };

void initPart(Object& object, MeshKind kind, Vec origin = {}) {
    object.used = 1;
    object.kind = kind;
    object.position = vertex(origin);
    object.scale = {Unit,Unit,Unit};
}

void cap(Object& object, int ring, Paint paint, bool reverse) {
    constexpr int tiles[][4] = {{0,1,2,3},{4,5,6,7},{0,3,4,7}};
    for (const auto& corners : tiles) {
        if (reverse) pushFace(object,paint,ring+corners[3],ring+corners[2],ring+corners[1],ring+corners[0]);
        else pushFace(object,paint,ring+corners[0],ring+corners[1],ring+corners[2],ring+corners[3]);
    }
}

template<int N>
void armor(Object& object, Direction direction, const Section (&sections)[N],
           const Panels (&panels)[N-1], Paint bottom, Paint top) {
    const int base = object.vertices;
    for (const Section& section : sections) {
        const int a = section.width, b = section.depth, c = section.chamfer;
        const int u[] = {-a+c,a-c,a,a,a-c,-a+c,-a,-a};
        const int v[] = {-b,-b,-b+c,b-c,b,b,b-c,-b+c};
        for (int i=0; i<8; ++i) {
            const Vec corner = direction == Vertical ? Vec{u[i],v[i],0} : Vec{u[i],0,-v[i]};
            pushPoint(object,add(section.center,corner));
        }
    }
    for (int ring=0; ring<N-1; ++ring) {
        const Panels paint = panels[ring];
        for (int edge=0; edge<8; ++edge) {
            const int a = base+ring*8+edge, b = base+ring*8+((edge+1)&7);
            const Paint color = edge&1 ? paint.corner : edge == 0 ? paint.front :
                                edge == 4 ? paint.back : paint.side;
            pushFace(object,color,a,b,b+8,a+8);
        }
    }
    cap(object,base,bottom,true);
    cap(object,base+(N-1)*8,top,false);
}

void block(Object& object, Vec center, Vec half, Paint sides, Paint top, Paint front) {
    const int base = object.vertices;
    for (int layer=-1; layer<=1; layer+=2) {
        pushPoint(object,add(center,{-half.x,-half.y,layer*half.z}));
        pushPoint(object,add(center,{half.x,-half.y,layer*half.z}));
        pushPoint(object,add(center,{half.x,half.y,layer*half.z}));
        pushPoint(object,add(center,{-half.x,half.y,layer*half.z}));
    }
    pushFace(object,sides,base+3,base+2,base+1,base);
    for (int i=0; i<4; ++i) {
        const int j = (i+1)&3;
        pushFace(object,i == 0 ? front : sides,base+i,base+j,base+j+4,base+i+4);
    }
    pushFace(object,top,base+4,base+5,base+6,base+7);
}

int roofHeight(int y) {
    // The radar mount and vents follow the same sloped panels as the chassis.
    if (y < 120) return 993-(y+240)*63/360;
    if (y < 345) return 930-(y-120)*7/225;
    return 923-(y-345)*27/225;
}

void vent(Object& object, int x) {
    const int base = object.vertices;
    block(object,{x,450,0},{74,90,24},Slate,Indigo,Teal);
    for (int i=0; i<8; ++i) {
        Vertex& p = object.points[base+i];
        p.z = roofHeight(p.y)+p.z+25;
    }
}

void antenna(Object& object, int baseZ) {
    const int base = object.vertices;
    constexpr int widths[] = {15,15,27,20};
    const int heights[] = {baseZ,382,397,419};
    for (int ring=0; ring<4; ++ring) {
        const int r = widths[ring], z = heights[ring];
        pushPoint(object,{-288-r,24-r,z});
        pushPoint(object,{-288+r,24-r,z});
        pushPoint(object,{-288+r,24+r,z});
        pushPoint(object,{-288-r,24+r,z});
    }
    pushFace(object,Slate,base+3,base+2,base+1,base);
    constexpr Paint paint[] = {Indigo,Teal,Ice};
    for (int ring=0; ring<3; ++ring) {
        for (int edge=0; edge<4; ++edge) {
            const int a = base+ring*4+edge, b = base+ring*4+((edge+1)&3);
            pushFace(object,paint[ring],a,b,b+4,a+4);
        }
    }
    pushFace(object,Mint,base+12,base+13,base+14,base+15);
}

void makeChassis(Object& object) {
    initPart(object,Chassis);
    constexpr Section hull[] = {
        {{0,-758,767},167,65,35},{{0,-700,782},253,115,46},{{0,-602,830},310,155,55},
        {{0,-467,837},343,169,54},{{0,-240,842},352,151,58},{{0,120,808},361,122,43},
        {{0,345,802},357,121,42},{{0,570,785},298,111,37},{{0,667,777},227,67,30}
    };
    constexpr Panels color[] = {
        {Slate,Clay,Honey,Slate},{Teal,Ice,Sky,Slate},{Ice,Teal,Slate,Slate},
        {Chalk,Honey,Ember,Slate},{Sand,Honey,Clay,Slate},{Honey,Clay,Ember,Slate},
        {Chalk,Clay,Slate,Slate},{Slate,Teal,Slate,Slate}
    };
    armor(object,Longitudinal,hull,color,Ember,Slate);
    vent(object,-199);
    vent(object,199);
    block(object,{0,16,670},{183,399,79},Slate,Clay,Honey);
}

void makeRadar(Object& object) {
    constexpr int mountY = 155, mountZ = 940;
    initPart(object,Radar,{64,mountY,mountZ});
    // The pedestal, mount, and dish share a continuous shell.
    constexpr Section sections[] = {
        {{0,0,0},185,122,45},{{0,0,26},174,118,42},{{4,0,100},132,104,33},
        {{4,0,196},83,79,22},{{4,0,241},119,101,27},{{4,0,286},109,94,32},
        {{4,0,329},189,149,54},{{4,0,392},255,212,83},{{4,0,409},221,178,72},
        {{4,0,345},69,62,25}
    };
    constexpr Panels paint[] = {
        {Slate,Honey,Slate,Teal},{Clay,Clay,Honey,Slate},{Teal,Slate,Teal,Slate},
        {Slate,Slate,Chalk,Slate},{Chalk,Slate,Teal,Slate},{Slate,Clay,Slate,Clay},
        {Chalk,Slate,Chalk,Teal},{Honey,Honey,Ember,Honey},{Ice,Teal,Sky,Ice}
    };
    armor(object,Vertical,sections,paint,Slate,Indigo);
    for (int i=0; i<8; ++i) {
        Vertex& p = object.points[i];
        p.z = roofHeight(p.y+mountY)-mountZ+2;
    }
    for (int i=5*8; i<object.vertices; ++i) {
        Vertex& p = object.points[i];
        p.z += p.y/2;
    }
    antenna(object,roofHeight(mountY+24)-mountZ+2);
}

void makeLeg(Object& object, int side, int end) {
    const int stance = end < 0 ? 804 : 733;
    const int span = end < 0 ? 822 : 759;
    const int x = side*span, y = end*stance;
    const int kneeX = side*(span-80), kneeY = end*(stance-101);
    initPart(object,Leg,{x,y,0});

    // One shell joins the foot, shank, and elbow without internal caps.
    const Section leg[] = {
        {{0,-27,11},146,184,57},{{0,-20,69},151,186,61},{{0,-20,126},112,148,40},
        {{0,0,139},82,78,27},{{0,0,164},102,85,31},
        {{(kneeX-x)/3,(kneeY-y)/3,239},77,69,25},
        {{(kneeX-x)*2/3,(kneeY-y)*2/3,336},78,72,24},
        {{kneeX-x,kneeY-y,416},103,91,33},{{kneeX-x,kneeY-y,477},110,87,32},
        {{kneeX-x,kneeY-y,511},112,96,32},
        {{side*504-x,end*541-y,607},138,106,43},
        {{side*246-x,end*445-y,746},92,105,35}
    };
    constexpr Panels paint[] = {
        {Slate,Slate,Clay,Slate},{Honey,Slate,Honey,Teal},{Chalk,Slate,Chalk,Slate},
        {Slate,Clay,Honey,Slate},{Chalk,Slate,Teal,Slate},{Chalk,Teal,Ice,Slate},
        {Honey,Clay,Ember,Honey},{Indigo,Slate,Teal,Indigo},{Slate,Teal,Slate,Indigo},
        {Honey,Honey,Clay,Slate},{Chalk,Honey,Ember,Slate}
    };
    armor(object,Vertical,leg,paint,Slate,Slate);
}

} // namespace

void makeWalker(Scene& scene) {
    newScene(scene,false);
    scene.camera = {{0,0,620},24,19,2760};
    scene.grid = true;
    scene.hideAxes = true;
    makeChassis(scene.objects[0]);
    makeRadar(scene.objects[1]);
    makeLeg(scene.objects[2],-1,-1);
    makeLeg(scene.objects[3],1,-1);
    makeLeg(scene.objects[4],-1,1);
    makeLeg(scene.objects[5],1,1);
}

} // namespace nano
