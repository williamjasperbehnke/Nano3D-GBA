#include "animation.hpp"
#include "editor.hpp"
#include "projects.hpp"
#include "save.hpp"

namespace nano {

namespace {

using namespace draw;

constexpr const char* TransformNames[] = {"MOVE","ROTATE","SCALE"};
constexpr const char* Properties[] = {"POS","ROT","SCL"};
constexpr int Axes[] = {AxisX,AxisY,AxisZ};

void logo(int x, int y) {
    line(x+5,y,x+10,y+3,Orange);
    line(x+10,y+3,x+10,y+8,Orange);
    line(x+10,y+8,x+5,y+11,Orange);
    line(x+5,y+11,x,y+8,Orange);
    line(x,y+8,x,y+3,Orange);
    line(x,y+3,x+5,y,Orange);
    line(x,y+3,x+5,y+6,Gold);
    line(x+5,y+6,x+10,y+3,Gold);
    line(x+5,y+6,x+5,y+11,Orange);
}

void header(const Editor& e) {
    box(0,0,240,15,Back);
    box(0,15,240,1,Border);
    logo(5,2);
    label(20,4,"NANO3D",Text);
    const int count = objectCount(e.objects);
    const bool group = e.mode == ObjectMode && !e.timeline && count > 1;
    const bool highlight = e.mode != ObjectMode || e.timeline || group;
    box(64,2,50,11,highlight ? OrangeDark : PanelRaised);
    if (group) {
        number(68,4,count,Gold);
        label(78,4,"SEL",Gold);
    } else label(68,4,e.timeline ? "ANIMATE" : modeName(e.mode),highlight ? Gold : Muted);
    label(140,4,e.scene.orthographic ? "ORTHO" : "PERSP",Muted);
    box(174,4,1,7,Border);
    label(180,4,e.scene.wire ? "WIRE" : "SOLID",Muted);
}

void toolbar() {
    box(0,16,34,123,Panel);
    box(34,16,1,123,Border);
    label(5,19,"TOOL",Muted);
    constexpr const char* captions[] = {"MOVE","TURN","SIZE","+ADD","UNDO","REDO"};
    for (int i=0; i<ToolbarButtonCount; ++i) {
        const int y = ToolbarButtonTop+i*ToolbarButtonPitch;
        box(3,y,28,14,PanelRaised);
        box(3,y,28,1,Border);
        box(3,y,1,13,Border);
        box(4,y+13,27,1,Back);
        box(30,y+1,1,13,Back);
        label(5,y+4,captions[i],Text);
    }
}

void hierarchy(const Editor& e) {
    box(182,16,58,123,Panel);
    box(181,16,1,123,Border);
    label(186,20,"SCENE",Text);
    number(226,20,e.stats.objects,Orange);
    box(184,29,54,1,Border);
    int visible = 0;
    for (int i=0; i<MaxObjects; ++i) {
        const Object& object = e.scene.objects[i];
        if (!object.used) continue;
        const int y = 32+visible++*10;
        const bool selected = e.mode == ObjectMode ? e.objects&objectBit(i) : i == e.scene.active;
        box(184,y,54,9,selected ? OrangeDark : Panel);
        box(185,y+2,3,5,selected ? (i == e.scene.active ? Gold : Orange) : Dim);
        const char* name = object.kind == Cylinder ? "CYL" : MeshNames[object.kind];
        label(190,y+1,name,object.hidden ? Muted : selected ? Gold : Text);
        if (object.hidden) label(231,y+1,"H",selected ? Gold : Dim);
        else number(231,y+1,i+1,selected ? Gold : Muted);
    }
    if (!visible) label(190,34,"EMPTY",Dim);
    const int y = 94;
    box(184,y,54,1,Border);
    label(186,y+4,Properties[e.mode == ObjectMode ? e.property : Move],Muted);
    const char* basis = e.mode != ObjectMode || e.property == Scale ? "LOCAL" :
                        e.property == Rotate ? "EULER" : "WORLD";
    label(208,y+4,basis,Dim);
    if (e.scene.active >= 0) {
        const Object& object = e.scene.objects[e.scene.active];
        Vec p{};
        if (e.mode != ObjectMode && e.selection.index >= 0) {
            p = selectionCenter(object,e.mode,e.selection);
        } else if (e.mode == ObjectMode) {
            p = e.property == Move ? object.position.vec() :
                e.property == Rotate ? object.angle.vec() : object.scale.vec();
        }
        constexpr const char* letters[] = {"X","Y","Z"};
        const int values[] = {p.x,p.y,p.z};
        for (int i=0; i<3; ++i) {
            const int row = y+14+i*10;
            label(187,row,letters[i],Axes[i]);
            if (e.mode == ObjectMode && e.property == Rotate) {
                number(199,row,(values[i]*360+128)>>8,Text);
            } else if (e.mode == ObjectMode || e.selection.index >= 0) {
                fixed(199,row,values[i],Text);
            } else {
                label(199,row,"-",Dim);
            }
        }
    }
}

void stats(const Editor& e, Rect v) {
    if (e.fullscreen && !e.diagnostics) return;
    if (!e.diagnostics) {
        box(v.x+3,v.y+3,73,11,Panel);
        label(v.x+6,v.y+5,"V",Dim);
        number(v.x+14,v.y+5,e.stats.vertices,Muted);
        label(v.x+40,v.y+5,"F",Dim);
        number(v.x+48,v.y+5,e.stats.faces,Muted);
        return;
    }
    const int x = v.x+3, y = v.y+3;
    box(x,y,138,22,Back);
    label(x+3,y+3,"FPS",Orange);
    number(x+23,y+3,e.fps,Text);
    label(x+43,y+3,"TRI",Muted);
    number(x+63,y+3,e.stats.triangles,Text);
    label(x+90,y+3,"VIS",Muted);
    number(x+109,y+3,e.stats.drawn,Text);
    label(x+3,y+13,"RAM",Muted);
    const int reserved = renderBytes()+historyBytes()+cacheBytes()+sizeof(Editor)+
                         sizeof(Scene)+16+MaxObjects*(22+MaxVertices*6+MaxFaces*6);
    number(x+23,y+13,(reserved+1023)/1024,Text);
    label(x+43,y+13,"K",Muted);
    label(x+55,y+13,"V",Muted);
    number(x+65,y+13,e.stats.vertices,Text);
    label(x+90,y+13,"F",Muted);
    number(x+100,y+13,e.stats.faces,Text);
}

void compass(const Editor& e, Rect v) {
    const int x = v.x+v.w-15, y = v.y+v.h-15;
    if (e.fullscreen || e.scene.hideAxes) return;
    const int c = cosine(e.scene.camera.yaw), s = sine(e.scene.camera.yaw);
    const int p = sine(e.scene.camera.pitch), q = cosine(e.scene.camera.pitch);
    const int xx[] = {c*8>>12,-(s*8>>12),0};
    const int yy[] = {-((s*p>>12)*8>>12),-((c*p>>12)*8>>12),-(q*8>>12)};
    box(x-12,y-12,24,24,Panel);
    for (int i=0; i<3; ++i) {
        line(x,y,x+xx[i],y+yy[i],Axes[i]);
        box(x+xx[i]-1,y+yy[i]-1,3,3,Axes[i]);
    }
    pixel(x,y,Text);
}

void crosshair(int x, int y) {
    line(x-CrosshairRadius,y,x-2,y,Black);
    line(x+2,y,x+CrosshairRadius,y,Black);
    line(x,y-CrosshairRadius,x,y-2,Black);
    line(x,y+2,x,y+CrosshairRadius,Black);
    pixel(x,y,White);
    pixel(x-4,y,White);
    pixel(x+4,y,White);
    pixel(x,y-4,White);
    pixel(x,y+4,White);
}

void timelineStatus(const Editor& e) {
    box(0,118,240,21,Panel);
    box(0,118,240,1,Border);
    int ink = e.playing ? Orange : Text;
    label(4,121,e.playing ? "PLAY" : "FRAME",ink);
    number(40,121,e.frame+1,ink);
    label(56,121,"/60",Muted);
    const Object* object = e.scene.active >= 0 ? &e.scene.objects[e.scene.active] : nullptr;
    if (object) {
        const int count = objectCount(e.objects);
        if (count > 1) {
            number(86,121,count,Orange);
            label(94,121,"SELECTED",Text);
        } else label(86,121,MeshNames[object->kind],object->hidden ? Dim : Text);
        label(151,121,"KEYS",Muted);
        number(181,121,object->keyCount,Text);
        label(190,121,"/8",Muted);
    } else {
        label(86,121,"NO OBJECT",Dim);
    }
    constexpr int start = 5, span = 229;
    box(start,133,span+1,3,Back);
    for (int t=0; t<AnimationFrames; t+=15) {
        box(start+t*span/(AnimationFrames-1),132,1,5,Border);
    }
    if (object) {
        for (int i=0; i<object->keyCount; ++i) {
            const int x = start+object->keys[i].frame*span/(AnimationFrames-1);
            box(x-1,132,3,5,Orange);
        }
    }
    const int marker = start+e.frame*span/(AnimationFrames-1);
    box(marker,130,1,9,White);

    box(0,139,240,21,Back);
    box(0,139,240,1,Border);
    label(4,142,e.playing ? "A PAUSE  SEL KEY  START TOOLS  B EXIT" :
                           "A PLAY  SEL KEY  START TOOLS  B EXIT",Text);
    label(4,152,"LEFT/RIGHT FRAME  UP/DOWN OBJECT",Muted);
}

void fullscreenFooter(bool objectMode, const char* message = nullptr) {
    constexpr int top = FullscreenFooterTop;
    box(0,top,Width,Height-top,Back);
    box(0,top,Width,1,Border);
    if (message) {
        label(4,top+3,message,Orange);
    } else {
        label(4,top+3,"L ORBIT  R PAN",Muted);
        label(95,top+3,objectMode ? "R+A MULTI  START TOOLS" : "START TOOLS  SEL MODE",Text);
    }
}

void defaultStatus(const Editor& e) {
    if (e.fullscreen) {
        fullscreenFooter(e.mode == ObjectMode);
        return;
    }
    box(0,139,240,1,Border);
    label(4,142,e.mode == ObjectMode ? "A PICK  R+A MULTI  B CLEAR  START TOOLS" :
                e.mode == VertexMode ? "A TOGGLE VERTEX  B CLEAR  START TOOLS" :
                                      "A PICK  B CLEAR  SEL MODE  START TOOLS",Text);
    label(4,152,e.mode == ObjectMode ? "L ORBIT  R PAN  L+R ZOOM  SEL MODE" : "L ORBIT  R PAN  L+R ZOOM",Muted);
}

void status(const Editor& e) {
    if (!e.timeline && e.fullscreen && e.menu == Closed && !e.modal.active) {
        fullscreenFooter(e.mode == ObjectMode,e.toast);
        return;
    }
    box(0,139,240,21,Back);
    box(0,139,240,1,Border);
    if (e.menu != Closed) {
        label(4,142,"D-PAD MOVE  A CHOOSE  B BACK",Text);
        label(4,152,e.menu == Hierarchy && e.mode == ObjectMode ? "L/R TABS  R+A MULTI-SELECT" :
                    e.menu >= Tools && e.menu <= FileMenu ? "L/R OR LEFT/RIGHT SWITCH TABS" : "START CLOSE MENU",Muted);
        return;
    }
    if (e.modal.active && !e.modal.selectedAxis) {
        label(4,142,"LEFT X   RIGHT Y   UP Z",Text);
        label(4,152,"A LOCK AXIS   B CANCEL",Muted);
    } else if (e.modal.active) {
        label(4,142,"D-PAD ADJUST  A APPLY  B CANCEL",Text);
        label(4,152,"L COARSE  R FINE  SEL AXIS",Muted);
    } else {
        label(4,142,e.toast,Orange);
        label(4,152,e.timeline ? (e.playing ? "A PAUSE  SEL KEY  START TOOLS  B EXIT" :
                                             "A PLAY  SEL KEY  START TOOLS  B EXIT") :
                                 "L ORBIT  R PAN  L+R ZOOM",Muted);
    }
}

void popup(const Editor& e) {
    MenuItem list[16];
    const int count = items(e,list);
    constexpr int x = 43, y = 25, w = 154;
    const bool tabs = e.menu >= Tools && e.menu <= FileMenu;
    const int rows = clamp(count,0,8);
    const int height = 26+rows*10;
    box(x+3,y+3,w,height,Black);
    box(x,y,w,height,Panel);
    frame(x,y,w,height,Border);
    box(x+1,y+1,w-2,14,PanelRaised);
    if (tabs) {
        constexpr const char* captions[] = {"TOOLS","SCENE","VIEW","FILE"};
        for (int i=0; i<4; ++i) {
            const int u = x+2+i*38;
            if (e.menu == i+1) box(u,y+2,37,12,OrangeDark);
            label(u+3,y+4,captions[i],e.menu == i+1 ? Gold : Muted);
        }
    } else {
        const char* title = e.menu == Confirm && e.confirm == SaveToProject ? "OVERWRITE PROJECT?" : menuTitle(e.menu);
        label(x+7,y+4,title,Orange);
    }
    for (int i=0; i<rows; ++i) {
        const int index = e.scroll+i;
        const MenuItem& item = list[index];
        const int u = x+4, v = y+17+i*10;
        const bool selected = index == e.row;
        if (selected) {
            box(u,v,w-8,10,OrangeDark);
            box(u,v,2,10,Orange);
        }
        if (e.menu == Palette) box(u+5,v+2,7,6,Material+item.value*5+4);
        label(u+(e.menu == Palette ? 16 : 6),v+1,item.text,
              !item.enabled ? Dim : selected ? Gold : Text);
        if (item.action == ObjectRow && item.value >= 0) {
            if (e.scene.objects[item.value].hidden) label(x+w-59,v+1,"HIDDEN",Muted);
            number(x+w-19,v+1,item.value+1,Muted);
            const bool marked = e.mode == ObjectMode ? e.objects&objectBit(item.value) : item.value == e.scene.active;
            if (marked) box(x+w-10,v+3,3,3,item.value == e.scene.active ? Gold : Orange);
        }
    }
    if (count > 8) {
        box(x+w-4,y+17,1,80,Border);
        const int knob = 80*8/count;
        box(x+w-4,y+17+(80-knob)*e.scroll/(count-8),1,knob,Orange);
    }
    if (e.toast) label(x+6,y+height-8,e.toast,Orange);
}

void modalCard(const Editor& e, Rect v) {
    const Modal& m = e.modal;
    const int x = v.x+5, y = v.y+18;
    box(x,y,117,22,Back);
    box(x,y,2,22,m.axis < 0 ? Orange : Axes[m.axis]);
    label(x+6,y+3,TransformNames[m.tool],Text);
    if (m.axis >= 0) {
        constexpr const char* letters[] = {"X","Y","Z"};
        label(x+53,y+3,letters[m.axis],Axes[m.axis]);
    }
    if (m.selectedAxis) {
        if (m.tool == Rotate) number(x+6,y+13,m.amount*360/256,Gold);
        else fixed(x+6,y+13,m.tool == Scale ? Unit+m.amount : m.amount,Gold);
        const char* reference = m.tool == Move ? (e.mode == ObjectMode ? "WORLD" : "LOCAL") :
                                                 (e.mode == ObjectMode ? "AT ORIGIN" : "AT CENTER");
        label(x+55,y+13,reference,Muted);
    } else {
        label(x+6,y+13,"CHOOSE AXIS",Muted);
    }
}

constexpr int CardGap = 6;

constexpr Rect projectCard(int index) {
    const int w = (Width-(ProjectSlots+1)*CardGap)/ProjectSlots;
    return {CardGap+index*(w+CardGap),26,w,102};
}

struct ProjectSummary {
    int triangles = 0;
    bool animated = false;
};

ProjectSummary drawModelPreview(Scene& scene, Rect area) {
    scene.grid = false;
    scene.hideAxes = true;
    prepareGeometry(scene);
    frameProjectPreview(scene,area);
    const RenderStats visible = render(scene,area,ObjectMode,{},0,false,-1,Move);
    ProjectSummary summary;
    for (const Object& object : scene.objects) {
        if (!object.used) continue;
        summary.animated |= object.keyCount != 0;
        for (int i=0; i<object.faces; ++i) summary.triangles += object.polygons[i].count-2;
    }
    if (!visible.triangles) {
        const char* text = summary.triangles ? "HIDDEN" : "NO FACES";
        const int width = summary.triangles ? 36 : 48;
        label(area.x+(area.w-width)/2,area.y+(area.h-7)/2,text,Dim);
    }
    return summary;
}

void projectDetails(int x, int y, ProjectSummary summary) {
    number(x,y,summary.triangles,Text);
    const int digits = summary.triangles >= 1000 ? 4 : summary.triangles >= 100 ? 3 :
                       summary.triangles >= 10 ? 2 : 1;
    label(x+6*(digits+1),y,"TRI",Muted);
    label(x,y+10,summary.animated ? "ANIMATED" : "STATIC",summary.animated ? Gold : Dim);
}

void drawProjectCard(int index, Scene* scene, const BundledProject* bundled) {
    const Rect card = projectCard(index);
    const int x = card.x;
    box(x,card.y,card.w,card.h,Panel);
    if (bundled) {
        label(x+4,32,bundled->name,Text);
        label(x+4,41,bundled->detail,Text);
    } else {
        label(x+6,36,"PROJECT",Text);
        number(x+54,36,index+1,Text);
    }
    const Rect preview{x+2,51,card.w-4,51};
    if (scene) {
        projectDetails(x+6,108,drawModelPreview(*scene,preview));
    } else {
        box(preview.x,preview.y,preview.w,preview.h,View);
        label(x+21,72,"EMPTY",Dim);
    }
    frame(x,card.y,card.w,card.h,Border);
}

void drawSavedCard(int index, Scene* scene) { drawProjectCard(index,scene,nullptr); }

void drawBundledCard(int index, Scene* scene) {
    drawProjectCard(index,scene,&BundledProjects[index]);
}

void projectBrowser(Editor& e) {
    const bool confirming = e.menu == Confirm;
    const bool bundled = e.menu == BundledProjectMenu || (confirming && e.confirm == LoadBundled);
    if (e.projectBrowserDirty) {
        box(0,0,Width,Height,Back);
        box(0,17,Width,1,Border);
        label(6,6,bundled ? "BUNDLED PROJECTS" : "CARTRIDGE PROJECTS",Text);
        if (bundled) previewBundledProjects(drawBundledCard);
        else e.occupiedProjects = previewProjects(drawSavedCard);
        cacheBase();
        e.projectBrowserDirty = false;
    }
    const bool saving = e.menu == SaveProjectMenu || (confirming && e.confirm == SaveToProject);
    label(186,6,saving ? "SAVE" : "OPEN",Orange);
    if (!bundled && (e.occupiedProjects&objectBit(e.project))) {
        const Rect current = projectCard(e.project);
        label(current.x+11,130,"CURRENT",Gold);
    }
    const Rect selection = projectCard(confirming ? e.pendingProject : e.row);
    frame(selection.x,selection.y,selection.w,selection.h,Orange);
    frame(selection.x+1,selection.y+1,selection.w-2,selection.h-2,Gold);
    if (confirming) {
        popup(e);
        status(e);
    } else {
        box(0,140,Width,1,Border);
        label(4,145,saving ? "D-PAD OR L/R  A SAVE  B BACK" : "D-PAD OR L/R  A OPEN  B BACK",Text);
        if (e.toast) label(4,153,e.toast,Orange);
    }
    // Preview rendering borrows the regular viewport's geometry and frame caches.
    e.redrawView = e.redrawPanels = true;
}

} // namespace

void paint(Editor& e) {
    if (e.menu == SaveProjectMenu || e.menu == LoadProjectMenu || e.menu == BundledProjectMenu ||
        (e.menu == Confirm && (e.confirm == SaveToProject || e.confirm == LoadProject || e.confirm == LoadBundled))) {
        projectBrowser(e);
        return;
    }
    const Rect v = viewport(e);
    Pose base[MaxObjects];
    // Preview poses only while rendering. Editing, undo and saving always
    // see the base object plus its track.
    if (e.timeline) {
        for (int i=0; i<MaxObjects; ++i) {
            Object& object = e.scene.objects[i];
            if (!object.used) continue;
            base[i] = object.pose();
            const bool preview = e.modal.active && (e.modal.objects&objectBit(i));
            object.setPose(preview ? e.modal.preview[i] : animatedPose(object,e.frame));
        }
    }
    if (e.redrawPanels || e.redrawPoses) prepareGeometry(e.scene,e.redrawPanels);
    if (e.redrawView) {
        e.stats = render(e.scene,v,e.mode,e.selection,e.objects,!e.timeline || e.modal.active,
                         e.modal.active ? e.modal.axis : -1,e.modal.tool);
        if (e.recenter) {
            centerCursor(e.scene,e.mode,e.selection,e.x,e.y);
            e.x = clamp(e.x,v.x+2,v.x+v.w-3);
            e.y = clamp(e.y,v.y+2,!e.timeline && e.fullscreen ? FullscreenCursorBottom : v.y+v.h-3);
            e.recenter = false;
        }
        if (!e.timeline) compass(e,v);
    }
    if (e.redrawPanels && (!e.fullscreen || e.timeline)) {
        header(e);
        if (!e.timeline) {
            if (e.toolbar) toolbar();
            if (e.hierarchy) hierarchy(e);
            box(0,139,240,21,Back);
        }
    }
    if (!e.timeline && (e.redrawPanels || (e.fullscreen && e.redrawView))) defaultStatus(e);
    if (e.redrawView || e.redrawPanels) cacheBase();
    e.redrawView = e.redrawPanels = e.redrawPoses = false;
    if (!e.timeline || e.diagnostics) stats(e,v);
    if (e.timeline) timelineStatus(e);
    if (e.menu != Closed) popup(e);
    else if (e.modal.active) modalCard(e,v);
    else if (!e.timeline) crosshair(e.x,e.y);
    if (e.menu != Closed || e.modal.active || e.toast) status(e);
    if (e.timeline) {
        for (int i=0; i<MaxObjects; ++i) {
            if (e.scene.objects[i].used) e.scene.objects[i].setPose(base[i]);
        }
    }
}

} // namespace nano
