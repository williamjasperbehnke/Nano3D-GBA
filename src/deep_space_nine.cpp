#include "model.hpp"

namespace nano {

namespace {

enum Paint : uint8_t { Slate=0, Clay=1, Ember=2, Honey=3, Teal=7, Ice=8, Sky=9,
                       Indigo=10, Sand=14, Chalk=15 };

constexpr int PylonRoot = 1530;

struct Deck {
    int radius, height;
    Paint paint;
};

void initPart(Object& object, MeshKind kind) {
    object.used = 1;
    object.kind = kind;
    object.scale = {Unit,Unit,Unit};
}

Vec polar(int radius, int height, int angle) {
    return {radius*cosine(angle)>>12,radius*sine(angle)>>12,height};
}

template<int Profile>
void buildRing(Object& object, MeshKind kind, const Deck (&section)[Profile]) {
    constexpr int segments = 18;
    static_assert(segments*Profile <= MaxVertices && segments*Profile <= MaxFaces);
    initPart(object,kind);
    for (int i=0; i<segments; ++i) {
        for (Deck deck : section) pushPoint(object,polar(deck.radius,deck.height,i*256/segments));
    }
    for (int i=0; i<segments; ++i) {
        const int next = (i+1)%segments;
        const int bay = i%6;
        for (int j=0; j<Profile; ++j) {
            const int adjacent = (j+1)%Profile;
            Paint paint = section[j].paint;
            if (j == 0 && (bay == 1 || bay == 4)) paint = kind == DockRing ? Ember : Teal;
            if (j == 1 && (bay == 2 || bay == 3)) paint = kind == DockRing ? Sand : Ice;
            if (j == 2 && (bay == 0 || bay == 5)) paint = Slate;
            pushFace(object,paint,i*Profile+j,next*Profile+j,next*Profile+adjacent,i*Profile+adjacent);
        }
    }
}

void buildOps(Object& object) {
    constexpr int sides = 8;
    constexpr Deck decks[] = {{72,-720,Indigo},{167,-638,Slate},{280,-545,Sand},
                              {348,-361,Slate},{474,-234,Clay},{483,-123,Slate},
                              {434,22,Sand},{281,181,Slate},{246,274,Teal},
                              {237,355,Sand},{137,435,Chalk}};
    constexpr int count = sizeof(decks)/sizeof(*decks);
    static_assert(count*sides+2 <= MaxVertices && (count+1)*sides <= MaxFaces);
    initPart(object,Operations);
    for (Deck deck : decks) {
        for (int i=0; i<sides; ++i) pushPoint(object,polar(deck.radius,deck.height,16+i*32));
    }
    const int top = (count-1)*sides;
    const int bottomCenter = object.vertices;
    pushPoint(object,{0,0,decks[0].height});
    pushPoint(object,{0,0,decks[count-1].height});
    for (int i=0; i<sides; ++i) {
        const int next = (i+1)%sides;
        pushFace(object,Teal,next,i,bottomCenter);
        for (int j=0; j<count-1; ++j) {
            Paint paint = decks[j].paint;
            if (j == 8 && !(i&1)) paint = Ice;
            if (j == 4 && (i&1)) paint = Honey;
            const int a = j*sides+i, b = j*sides+next;
            pushFace(object,paint,a,b,b+sides,a+sides);
        }
        pushFace(object,i&1 ? Sand : Sky,top+i,top+next,bottomCenter+1);
    }
}

constexpr int Hex = 6;

void capHex(Object& object, int start, Paint paint, bool reverse) {
    if (reverse) {
        pushFace(object,paint,start+3,start+2,start+1,start);
        pushFace(object,paint,start+5,start+4,start+3,start);
    } else {
        pushFace(object,paint,start,start+1,start+2,start+3);
        pushFace(object,paint,start,start+3,start+4,start+5);
    }
}

void buildSpoke(Object& object) {
    const int base = object.vertices;
    constexpr int radius[] = {384,1514};
    constexpr int width[] = {130,173};
    constexpr int depth[] = {95,119};
    for (int i=0; i<2; ++i) {
        const int w = width[i], h = depth[i], x = radius[i]-PylonRoot;
        const Vec corners[] = {{x,-w,-h/2},{x,-w/2,-h},{x,w/2,-h},
                               {x,w,-h/2},{x,w,h/2},{x,-w,h/2}};
        for (Vec point : corners) pushPoint(object,point);
    }
    constexpr Paint sides[] = {Slate,Slate,Slate,Clay,Sand,Clay};
    for (int i=0; i<Hex; ++i) {
        const int a = base+i, b = base+(i+1)%Hex;
        pushFace(object,sides[i],a,b,b+Hex,a+Hex);
    }
    capHex(object,base,Slate,true);
    capHex(object,base+Hex,Slate,false);
}

void buildPylons(Object& object, int angle) {
    struct Section { int radius, height, thickness, width; };
    constexpr Section sections[] = {
        {1060,-1056,66,65},{1185,-1024,92,97},{1425,-922,103,111},
        {1624,-706,108,119},{1715,-449,127,133},{1692,-229,148,142},
        {1568,-33,156,201},{1697,192,137,143},{1687,427,116,128},
        {1534,685,103,109},{1322,889,97,103},{1166,1014,100,96},{1053,1064,60,70}
    };
    constexpr int count = sizeof(sections)/sizeof(*sections);
    static_assert((count+2)*Hex <= MaxVertices && count*Hex+8 <= MaxFaces);
    constexpr Paint skin[] = {Teal,Clay,Sand,Sand,Slate,Clay,Slate,Slate,Sand,Sand,Clay,Ice};
    initPart(object,Pylons);
    object.position = vertex(polar(PylonRoot,0,angle));
    object.angle.z = angle;
    for (Section section : sections) {
        const int r = section.radius-PylonRoot, t = section.thickness, w = section.width;
        const Vec points[] = {{r+t,-w/2,section.height},{r+t,w/2,section.height},
                              {r,w,section.height},{r-t,w/2,section.height},
                              {r-t,-w/2,section.height},{r,-w,section.height}};
        for (Vec point : points) pushPoint(object,point);
    }
    for (int j=0; j<count-1; ++j) {
        for (int i=0; i<Hex; ++i) {
            const int a = j*Hex+i, b = j*Hex+(i+1)%Hex;
            const Paint paint = i == 0 || j == 0 || j == count-2 ? skin[j] :
                                i == 3 || j == 5 || j == 6 ? Slate : Sand;
            pushFace(object,paint,a,b,b+Hex,a+Hex);
        }
    }
    capHex(object,0,Ember,true);
    capHex(object,(count-1)*Hex,Honey,false);
    buildSpoke(object);
}

} // namespace

void makeDeepSpaceNine(Scene& scene) {
    newScene(scene,false);
    scene.camera = {{0,0,0},235,21,3920};
    scene.grid = false;
    scene.hideAxes = true;
    constexpr Deck dock[] = {{1518,-137,Slate},{1611,-71,Slate},{1583,47,Sand},
                             {1320,119,Clay},{1311,-99,Slate}};
    constexpr Deck habitat[] = {{803,-95,Indigo},{884,-38,Teal},{859,105,Sand},
                                {677,153,Slate},{659,-68,Slate}};
    buildRing(scene.objects[0],DockRing,dock);
    buildRing(scene.objects[1],Habitat,habitat);
    buildOps(scene.objects[2]);
    for (int i=0; i<3; ++i) buildPylons(scene.objects[i+3],i*256/3);
}

} // namespace nano
