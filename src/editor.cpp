#include <cstring>

#include "animation.hpp"
#include "editor.hpp"
#include "save.hpp"

namespace nano {

const char* modeName(Mode mode) {
    constexpr const char* names[] = {"OBJECT","VERTEX","EDGE","FACE"};
    return names[mode];
}

const char* menuTitle(Menu menu) {
    constexpr const char* names[] = {"","TOOLS","SCENE","VIEW","PROJECT","ADD PRIMITIVE",
                                      "MESH SELECTION","FACE MATERIAL","REPLACE SCENE?","ANIMATION"};
    return names[menu];
}

draw::Rect viewport(const Editor& e) {
    if (e.timeline) return {0,16,240,102};
    if (e.fullscreen) return draw::Screen;
    const int x = e.toolbar ? 35 : 0;
    return {x,16,(e.hierarchy ? 181 : 240)-x,123};
}

static bool active(const Editor& e) { return e.scene.active >= 0; }
static bool visible(const Editor& e) {
    return active(e) && !e.scene.objects[e.scene.active].hidden;
}

static ObjectMask visibleObjects(const Editor& e) {
    ObjectMask mask = e.objects;
    for (int i=0; i<MaxObjects; ++i) {
        if (e.scene.objects[i].hidden) mask &= ~objectBit(i);
    }
    return mask;
}

static ObjectMask keyedObjects(const Editor& e) {
    ObjectMask mask = visibleObjects(e);
    for (int i=0; i<MaxObjects; ++i) {
        if ((mask&objectBit(i)) && findKey(e.scene.objects[i],e.frame) < 0) mask &= ~objectBit(i);
    }
    return mask;
}

static int freeObjects(const Scene& scene) {
    int count = 0;
    for (const Object& object : scene.objects) count += !object.used;
    return count;
}

static bool selected(const Editor& e) {
    return e.mode == ObjectMode ? visibleObjects(e) != 0 : visible(e) && e.selection.index >= 0;
}

int items(const Editor& e, MenuItem (&list)[16]) {
    int n = 0;
    switch (e.menu) {
    case Tools:
        list[n++] = {"Move",MoveTool,0,selected(e)};
        list[n++] = {"Rotate",RotateTool,0,selected(e)};
        list[n++] = {"Scale",ScaleTool,0,selected(e)};
        if (e.mode == ObjectMode) {
            list[n++] = {"Add primitive",AddMenu};
            const int count = objectCount(visibleObjects(e));
            list[n++] = {count > 1 ? "Duplicate selected" : "Duplicate object",Duplicate,0,
                         count > 0 && count <= freeObjects(e.scene)};
            list[n++] = {objectCount(e.objects) > 1 ? "Delete selected" : "Delete object",DeleteTool,0,active(e)};
        } else {
            list[n++] = {"Selection type",MeshMenu};
            if (e.mode == FaceMode) {
                list[n++] = {"Extrude face",Extrude,0,selected(e)};
                list[n++] = {"Subdivide face",Subdivide,0,selected(e)};
                list[n++] = {"Face material",ColorMenu,0,selected(e)};
            }
            if (e.mode == VertexMode) list[n++] = {"Merge 2 vertices",Merge,0,e.selection.second >= 0};
            list[n++] = {e.mode == EdgeMode ? "Delete edge and faces" : "Delete geometry",DeleteTool,0,selected(e)};
        }
        list[n++] = {"Undo",Undo};
        list[n++] = {"Redo",Redo};
        if (e.mode == ObjectMode) list[n++] = {"Animation timeline",OpenTimeline};
        list[n++] = {"Center selection",Center,0,active(e)};
        break;
    case Hierarchy:
        for (int i=0; i<MaxObjects; ++i) {
            if (e.scene.objects[i].used) {
                list[n++] = {MeshNames[e.scene.objects[i].kind],ObjectRow,i};
            }
        }
        if (!n) list[n++] = {"No objects",ObjectRow,-1,false};
        list[n++] = {"Add primitive",AddMenu};
        if (active(e)) {
            const bool grouped = e.mode == ObjectMode && objectCount(e.objects) > 1;
            list[n++] = {grouped ? (visibleObjects(e) ? "Hide selected" : "Show selected") :
                         (visible(e) ? "Hide active object" : "Show active object"),ToggleHidden};
        }
        break;
    case ViewMenu:
        list[n++] = {e.scene.wire ? "Shading: wire" : "Shading: solid",Solid};
        list[n++] = {e.scene.orthographic ? "Camera: ortho" : "Camera: persp",Projection};
        list[n++] = {e.scene.grid ? "Floor grid: on" : "Floor grid: off",GridToggle};
        list[n++] = {e.toolbar ? "Toolbar: on" : "Toolbar: off",ToolbarToggle};
        list[n++] = {e.hierarchy ? "Hierarchy: on" : "Hierarchy: off",HierarchyToggle};
        list[n++] = {e.fullscreen ? "Exit fullscreen" : "Fullscreen",Fullscreen};
        list[n++] = {e.scene.hideAxes ? "Axes: off" : "Axes: on",AxesToggle};
        list[n++] = {e.diagnostics ? "Diagnostics: on" : "Diagnostics: off",Diagnostics};
        break;
    case FileMenu:
        list[n++] = {"Save to cartridge",Save};
        list[n++] = {"Load from cartridge",Load};
        list[n++] = {"New empty scene",NewEmpty};
        list[n++] = {"Open sample scene",OpenSample};
        list[n++] = {"Open Aster Interceptor",OpenShowcase};
        list[n++] = {"Open Bastion Walker",OpenWalker};
        list[n++] = {"Open animated Aster",OpenAnimatedShowcase};
        list[n++] = {"Open Deep Space Nine",OpenDeepSpaceNine};
        break;
    case Add:
        for (int i=0; i<PrimitiveCount; ++i) list[n++] = {MeshNames[i],PrimitiveRow,i};
        break;
    case Mesh:
        for (int i=VertexMode; i<=FaceMode; ++i) list[n++] = {modeName(Mode(i)),ModeRow,i};
        break;
    case Palette:
        for (int i=0; i<16; ++i) list[n++] = {ColorNames[i],ColorRow,i};
        break;
    case Confirm:
        list[n++] = {"Keep editing",ConfirmNo};
        list[n++] = {"Replace scene",ConfirmYes};
        break;
    case Animation: {
        list[n++] = {"Move pose",MoveTool,0,selected(e)};
        list[n++] = {"Rotate pose",RotateTool,0,selected(e)};
        list[n++] = {"Scale pose",ScaleTool,0,selected(e)};
        list[n++] = {"Set keyframe",AddKey,0,selected(e)};
        list[n++] = {"Remove keyframe",DeleteKey,0,keyedObjects(e) != 0};
        list[n++] = {"Undo",Undo};
        list[n++] = {"Redo",Redo};
        list[n++] = {"Save to cartridge",Save};
        break;
    }
    case Closed:
        break;
    }
    return n;
}

static void notice(Editor& e, const char* message) {
    e.toast = message;
    e.toastUntil = e.now+135;
}

static void setMenu(Editor& e, Menu menu, int row = 0) {
    e.menu = menu;
    e.row = row;
    e.scroll = clamp(row-7,0,8);
    e.toast = nullptr;
}

static EditState state(const Editor& e) { return {e.selection,e.scene.active,e.mode,e.objects}; }

static void snapshot(Editor& e, int slot) { remember(slot,e.scene.objects[slot],state(e)); }

static void setMode(Editor& e, Mode mode) {
    e.redrawView = e.redrawPanels = true;
    e.mode = mode;
    if (mode != ObjectMode) e.lastMesh = mode;
    e.selection = {};
}

static void chooseObject(Editor& e, int slot) {
    e.scene.active = slot;
    e.objects = objectBit(slot);
    setMode(e,ObjectMode);
}

static int firstObject(ObjectMask mask) {
    for (int i=0; i<MaxObjects; ++i) {
        if (mask&objectBit(i)) return i;
    }
    return -1;
}

static void pickObjectSlot(Editor& e, int slot, bool additive) {
    if (!additive || e.mode != ObjectMode) {
        chooseObject(e,slot);
    } else if (slot >= 0) {
        const ObjectMask bit = objectBit(slot);
        e.objects ^= bit;
        const ObjectMask visible = visibleObjects(e);
        if ((e.objects&bit) && ((visible&bit) || !visible)) e.scene.active = slot;
        else if (!(e.objects&objectBit(e.scene.active))) e.scene.active = firstObject(visible ? visible : e.objects);
        setMode(e,ObjectMode);
    }
}

void initEditor(Editor& e) {
    if (loadScene(e.scene)) notice(e,"CARTRIDGE SCENE LOADED");
    else newScene(e.scene,true);
    e.objects = objectBit(e.scene.active);
    e.toolbar = e.hierarchy = true;
    e.redrawView = e.redrawPanels = true;
    e.lastMesh = FaceMode;
    e.recenter = true;
}

static void setTimeline(Editor& e, bool enabled) {
    e.timeline = enabled;
    e.playing = false;
    e.frame = 0;
    e.recenter = true;
    setMode(e,ObjectMode);
}

static void capturePoses(const Editor& e, ObjectMask slots, Pose (&poses)[MaxObjects]) {
    for (int i=0; i<MaxObjects; ++i) {
        if (!(slots&objectBit(i))) continue;
        const Object& object = e.scene.objects[i];
        poses[i] = e.timeline ? animatedPose(object,e.frame) : object.pose();
    }
}

static bool canKey(const Editor& e, ObjectMask slots) {
    for (int i=0; i<MaxObjects; ++i) {
        if ((slots&objectBit(i)) && !hasKeySpace(e.scene.objects[i],e.frame)) return false;
    }
    return true;
}

static void recordKeys(Editor& e, ObjectMask slots, const Pose (&poses)[MaxObjects]) {
    if (!slots) {
        notice(e,"SELECT A VISIBLE OBJECT");
        return;
    }
    if (!canKey(e,slots)) {
        notice(e,"LIMIT: 8 KEYS PER OBJECT");
        return;
    }
    ObjectMask changes = slots;
    bool added = false;
    for (int i=0; i<MaxObjects; ++i) {
        if (!(slots&objectBit(i))) continue;
        const Object& object = e.scene.objects[i];
        const int key = findKey(object,e.frame);
        if (key < 0) added = true;
        else if (std::memcmp(&poses[i],&object.keys[key].pose,sizeof(Pose)) == 0) changes &= ~objectBit(i);
    }
    if (!changes) {
        notice(e,"KEYFRAME UNCHANGED");
        return;
    }
    remember(e.scene,changes,state(e));
    for (int i=0; i<MaxObjects; ++i) {
        if (changes&objectBit(i)) setKey(e.scene.objects[i],e.frame,poses[i]);
    }
    e.redrawPoses = e.redrawView = true;
    notice(e,objectCount(slots) > 1 ? "SELECTION KEYED" : added ? "KEYFRAME ADDED" : "KEYFRAME UPDATED");
}

static void keyCurrentPoses(Editor& e) {
    const ObjectMask slots = visibleObjects(e);
    Pose poses[MaxObjects];
    capturePoses(e,slots,poses);
    recordKeys(e,slots,poses);
}

static void beginTransform(Editor& e, Transform tool) {
    Modal& modal = e.modal;
    modal.objects = e.mode == ObjectMode ? visibleObjects(e) : 0;
    if (e.timeline && !canKey(e,modal.objects)) {
        notice(e,"LIMIT: 8 KEYS PER OBJECT");
        return;
    }
    e.redrawPanels = e.redrawView = true;
    if (e.mode != ObjectMode) modal.before = e.scene.objects[e.scene.active];
    modal.state = state(e);
    capturePoses(e,modal.objects,modal.original);
    for (int i=0; i<MaxObjects; ++i) {
        if (modal.objects&objectBit(i)) modal.preview[i] = modal.original[i];
    }
    modal.tool = e.property = tool;
    modal.axis = -1;
    modal.amount = 0;
    modal.active = true;
    modal.selectedAxis = false;
    e.toast = nullptr;
}

static void applyModalPoses(Editor& e, bool preview) {
    for (int i=0; i<MaxObjects; ++i) {
        if (e.modal.objects&objectBit(i)) {
            e.scene.objects[i].setPose(preview ? e.modal.preview[i] : e.modal.original[i]);
        }
    }
}

static void resetTransform(Editor& e) {
    for (int i=0; i<MaxObjects; ++i) {
        if (e.modal.objects&objectBit(i)) e.modal.preview[i] = e.modal.original[i];
    }
    if (e.timeline) e.redrawPoses = true;
    else if (e.mode == ObjectMode) applyModalPoses(e,false);
    else e.scene.objects[e.scene.active] = e.modal.before;
}

static void updateTransform(Editor& e, const Input& input) {
    Modal& modal = e.modal;
    Object& object = e.scene.objects[e.scene.active];
    if (input.hit(B)) {
        e.redrawPanels = e.redrawView = true;
        resetTransform(e);
        modal.active = false;
        notice(e,"TRANSFORM CANCELLED");
        return;
    }
    if (!modal.selectedAxis) {
        if (input.pressed&(Left|Right|Up)) e.redrawView = true;
        if (input.hit(Left)) modal.axis = 0;
        if (input.hit(Right)) modal.axis = 1;
        if (input.hit(Up)) modal.axis = 2;
        if (input.hit(A) && modal.axis >= 0) modal.selectedAxis = true;
        return;
    }
    if (input.hit(Select)) {
        e.redrawPanels = e.redrawView = true;
        resetTransform(e);
        modal.selectedAxis = false;
        modal.amount = 0;
        return;
    }
    if (input.hit(A)) {
        e.redrawView = true;
        if (e.timeline) {
            modal.active = false;
            recordKeys(e,modal.objects,modal.preview);
            e.redrawPoses = true;
            return;
        }
        bool changed = false;
        if (e.mode == ObjectMode) {
            ObjectMask changes = modal.objects;
            for (int i=0; i<MaxObjects; ++i) {
                if ((changes&objectBit(i)) && std::memcmp(&modal.original[i],&modal.preview[i],sizeof(Pose)) == 0) {
                    changes &= ~objectBit(i);
                }
            }
            changed = changes != 0;
            if (changed) {
                applyModalPoses(e,false);
                remember(e.scene,changes,modal.state);
                applyModalPoses(e,true);
            }
        } else {
            changed = std::memcmp(&object,&modal.before,sizeof(Object)) != 0;
            if (changed) remember(e.scene.active,modal.before,modal.state);
        }
        modal.active = false;
        notice(e,changed ? "TRANSFORM APPLIED" : "NO CHANGE");
        return;
    }
    const int sign = int(input.step(Up) || input.step(Right))-int(input.step(Down) || input.step(Left));
    if (!sign) return;
    const bool fine = input.modifiers&R;
    const bool coarse = input.modifiers&L;
    int step = modal.tool == Rotate ? 4 : modal.tool == Move ? 32 : 16;
    if (fine) step /= 4;
    else if (coarse) step *= 4;
    const int moveLimit = e.mode == ObjectMode ? SceneLimit*2 : CoordinateLimit*2;
    int low = modal.tool == Scale ? -240 : modal.tool == Rotate ? -256 : -moveLimit;
    int high = modal.tool == Scale ? 768 : modal.tool == Rotate ? 256 : moveLimit;
    if (modal.tool == Move) {
        for (int i=0; i<MaxObjects; ++i) {
            if (!(modal.objects&objectBit(i))) continue;
            const Vertex p = modal.original[i].position;
            const int coordinate = modal.axis == 0 ? p.x : modal.axis == 1 ? p.y : p.z;
            low = clamp(-SceneLimit-coordinate,low,high);
            high = clamp(SceneLimit-coordinate,low,high);
        }
    }
    modal.amount = clamp(modal.amount+sign*step,low,high);
    e.redrawView = true;
    if (e.mode == ObjectMode) {
        for (int i=0; i<MaxObjects; ++i) {
            if (modal.objects&objectBit(i)) {
                modal.preview[i] = transformPose(modal.original[i],modal.tool,modal.axis,modal.amount);
            }
        }
        if (e.timeline) e.redrawPoses = true;
        else {
            applyModalPoses(e,true);
            e.redrawPanels = true;
        }
    } else {
        e.redrawPanels = true;
        applyTransform(object,modal.before,e.mode,e.selection,modal.tool,modal.axis,modal.amount);
    }
}

static void replaceScene(Editor& e) {
    if (e.confirm == Load && !loadScene(e.scene)) {
        notice(e,"NO VALID CARTRIDGE SCENE");
        return;
    }
    if (e.confirm == OpenAnimatedShowcase) animateShowcase(e.scene);
    else if (e.confirm == OpenDeepSpaceNine) makeDeepSpaceNine(e.scene);
    else if (e.confirm == OpenWalker) makeWalker(e.scene);
    else if (e.confirm == OpenShowcase) makeShowcase(e.scene);
    else if (e.confirm != Load) newScene(e.scene,e.confirm == OpenSample);
    clearHistory();
    e.objects = objectBit(e.scene.active);
    setTimeline(e,e.confirm == OpenAnimatedShowcase);
    if (e.timeline) {
        e.playing = true;
        e.playedAt = e.now;
    }
    notice(e,e.confirm == Load ? "CARTRIDGE SCENE LOADED" :
             e.confirm == OpenAnimatedShowcase ? "ANIMATED ASTER OPENED" :
             e.confirm == OpenDeepSpaceNine ? "DEEP SPACE NINE OPENED" :
             e.confirm == OpenWalker ? "BASTION WALKER OPENED" :
             e.confirm == OpenShowcase ? "ASTER INTERCEPTOR OPENED" :
             e.confirm == OpenSample ? "SAMPLE SCENE OPENED" : "EMPTY SCENE CREATED");
}

static Vertex spawnPosition(const Scene& scene, int index, MeshKind kind) {
    constexpr Vec offsets[] = {{0,0,0},{2,-2,0},{-2,2,0},{2,2,0},{-2,-2,0},
                               {4,0,0},{-4,0,0},{0,4,0},{0,-4,0},{4,-4,0},{-4,4,0}};
    const Vec target = scene.camera.target.vec();
    const int height = kind == Plane ? 0 : Unit;
    const Vec center{target.x/Unit*Unit,target.y/Unit*Unit,height};
    for (Vec offset : offsets) {
        const Vertex candidate = vertex(add(center,{offset.x*Unit,offset.y*Unit,0}),SceneLimit);
        bool occupied = false;
        for (int i=0; i<MaxObjects; ++i) {
            if (i == index || !scene.objects[i].used) continue;
            const Vec delta = sub(scene.objects[i].position.vec(),candidate.vec());
            occupied |= delta.x > -2*Unit && delta.x < 2*Unit && delta.y > -2*Unit && delta.y < 2*Unit;
        }
        if (!occupied) return candidate;
    }
    return vertex(center,SceneLimit);
}

static void duplicateObjects(Editor& e) {
    Scene& scene = e.scene;
    const ObjectMask source = visibleObjects(e);
    const int count = objectCount(source);
    if (!count || count > freeObjects(scene)) {
        notice(e,"SCENE LIMIT: 6 OBJECTS");
        return;
    }
    ObjectMask copies = 0;
    int needed = count;
    for (int i=0; i<MaxObjects && needed; ++i) {
        if (scene.objects[i].used) continue;
        copies |= objectBit(i);
        --needed;
    }
    int low = -128, high = 128;
    for (int i=0; i<MaxObjects; ++i) {
        if (!(source&objectBit(i))) continue;
        const Object& object = scene.objects[i];
        low = clamp(-SceneLimit-object.position.x,low,high);
        high = clamp(SceneLimit-object.position.x,low,high);
        for (int k=0; k<object.keyCount; ++k) {
            const int x = object.keys[k].pose.position.x;
            low = clamp(-SceneLimit-x,low,high);
            high = clamp(SceneLimit-x,low,high);
        }
    }
    const int offset = high == 128 ? high : -low > high ? low : high;
    remember(scene,copies,state(e));
    ObjectMask remaining = copies;
    int focus = firstObject(copies);
    for (int i=0; i<MaxObjects; ++i) {
        if (!(source&objectBit(i))) continue;
        const int target = firstObject(remaining);
        remaining &= ~objectBit(target);
        Object& copy = scene.objects[target];
        copy = scene.objects[i];
        copy.position.x += offset;
        for (int k=0; k<copy.keyCount; ++k) copy.keys[k].pose.position.x += offset;
        if (i == scene.active) focus = target;
    }
    e.objects = copies;
    scene.active = focus;
    e.recenter = true;
    notice(e,count > 1 ? "SELECTION DUPLICATED" : "OBJECT DUPLICATED");
}

static void activate(Editor& e, MenuItem item) {
    if (!item.enabled) {
        notice(e,"TOOL UNAVAILABLE");
        return;
    }
    e.menu = Closed;
    e.toast = nullptr;
    Scene& scene = e.scene;
    const int slot = scene.active;
    switch (item.action) {
    case Duplicate: case PrimitiveRow: case DeleteTool: case Extrude: case Subdivide: case Merge:
    case ColorRow: case Undo: case Redo: case Center: case ConfirmYes: case Solid: case Projection:
    case GridToggle: case AxesToggle: case ToolbarToggle: case HierarchyToggle: case Fullscreen:
        e.redrawPanels = e.redrawView = true;
        break;
    default:
        break;
    }
    switch (item.action) {
    case MoveTool:
    case RotateTool:
    case ScaleTool:
        if (selected(e)) beginTransform(e,Transform(item.action-MoveTool));
        else notice(e,"SELECT GEOMETRY FIRST");
        break;
    case AddMenu:
        if (freeSlot(scene) < 0) notice(e,"SCENE LIMIT: 6 OBJECTS");
        else setMenu(e,Add);
        break;
    case PrimitiveRow: {
        const int index = freeSlot(scene);
        if (index < 0) {
            notice(e,"SCENE LIMIT: 6 OBJECTS");
            break;
        }
        snapshot(e,index);
        makePrimitive(scene.objects[index],MeshKind(item.value));
        scene.objects[index].position = spawnPosition(scene,index,MeshKind(item.value));
        chooseObject(e,index);
        e.recenter = true;
        notice(e,"PRIMITIVE ADDED");
        break;
    }
    case Duplicate:
        duplicateObjects(e);
        break;
    case DeleteTool:
        if (e.mode == ObjectMode) {
            const ObjectMask slots = e.objects;
            remember(scene,slots,state(e));
            for (int i=0; i<MaxObjects; ++i) {
                if (slots&objectBit(i)) scene.objects[i].used = 0;
            }
            chooseObject(e,-1);
            notice(e,objectCount(slots) > 1 ? "SELECTION DELETED" : "OBJECT DELETED");
        } else {
            snapshot(e,slot);
            eraseGeometry(scene.objects[slot],e.mode,e.selection);
            notice(e,e.mode == EdgeMode ? "EDGE AND SHARED FACES DELETED" : "GEOMETRY DELETED");
        }
        break;
    case MeshMenu:
        setMenu(e,Mesh,e.mode-VertexMode);
        break;
    case Extrude:
    case Subdivide: {
        e.modal.before = scene.objects[slot];
        const EditState before = state(e);
        const bool done = item.action == Extrude ? extrude(scene.objects[slot],e.selection)
                                                 : subdivide(scene.objects[slot],e.selection);
        if (done) {
            remember(slot,e.modal.before,before);
            notice(e,item.action == Extrude ? "FACE EXTRUDED" : "FACE SUBDIVIDED");
        } else notice(e,"MESH LIMIT OR DEGENERATE FACE");
        break;
    }
    case Merge:
        snapshot(e,slot);
        merge(scene.objects[slot],e.selection);
        notice(e,"VERTICES MERGED");
        break;
    case ColorMenu:
        setMenu(e,Palette,scene.objects[slot].polygons[e.selection.index].color);
        break;
    case ColorRow: {
        Face& face = scene.objects[slot].polygons[e.selection.index];
        if (face.color != item.value) {
            snapshot(e,slot);
            face.color = item.value;
        }
        notice(e,"FACE MATERIAL SET");
        break;
    }
    case ModeRow:
        setMode(e,Mode(item.value));
        break;
    case ToggleHidden: {
        const ObjectMask slots = e.mode == ObjectMode ? e.objects : objectBit(slot);
        const ObjectMask visible = visibleObjects(e)&slots;
        const bool hide = visible != 0;
        remember(scene,hide ? visible : slots,state(e));
        for (int i=0; i<MaxObjects; ++i) {
            if (slots&objectBit(i)) scene.objects[i].hidden = hide;
        }
        setMode(e,ObjectMode);
        notice(e,objectCount(slots) > 1 ? (hide ? "SELECTION HIDDEN" : "SELECTION VISIBLE") :
                 (hide ? "OBJECT HIDDEN  /  SHOW IN SCENE" : "OBJECT VISIBLE"));
        break;
    }
    case ObjectRow:
        chooseObject(e,item.value);
        e.recenter = true;
        break;
    case Undo:
    case Redo: {
        EditState restored = state(e);
        const bool changed = item.action == Undo ? undo(scene,restored) : redo(scene,restored);
        if (changed) {
            e.objects = restored.objects;
            e.mode = e.timeline ? ObjectMode : restored.mode;
            e.selection = e.timeline ? Selection{} : restored.selection;
            if (e.mode != ObjectMode) e.lastMesh = e.mode;
        }
        notice(e,changed ? (item.action == Undo ? "EDIT UNDONE" : "EDIT REDONE") :
                           (item.action == Undo ? "NOTHING TO UNDO" : "NOTHING TO REDO"));
        break;
    }
    case Center: {
        Vec center{};
        ObjectMask mask = visibleObjects(e);
        if (!mask) mask = e.objects;
        if (e.mode == ObjectMode) {
            for (int i=0; i<MaxObjects; ++i) {
                if (mask&objectBit(i)) center = add(center,scene.objects[i].position.vec());
            }
            const int n = objectCount(mask);
            center = {center.x/n,center.y/n,center.z/n};
        } else center = world(scene.objects[slot],selectionCenter(scene.objects[slot],e.mode,e.selection));
        scene.camera.target = vertex(center,SceneLimit);
        e.recenter = true;
        notice(e,"VIEW CENTERED ON SELECTION");
        break;
    }
    case Save:
        notice(e,saveScene(scene) ? "SCENE SAVED TO CARTRIDGE" : "CARTRIDGE WRITE FAILED");
        break;
    case Load:
    case NewEmpty:
    case OpenSample:
    case OpenShowcase:
    case OpenWalker:
    case OpenAnimatedShowcase:
    case OpenDeepSpaceNine:
        e.confirm = item.action;
        setMenu(e,Confirm);
        break;
    case ConfirmYes:
        replaceScene(e);
        break;
    case ConfirmNo:
        setMenu(e,FileMenu);
        break;
    case Solid:
        scene.wire = !scene.wire;
        break;
    case Projection:
        scene.orthographic = !scene.orthographic;
        break;
    case GridToggle:
        scene.grid = !scene.grid;
        break;
    case AxesToggle:
        scene.hideAxes = !scene.hideAxes;
        break;
    case ToolbarToggle:
        e.toolbar = !e.toolbar;
        break;
    case HierarchyToggle:
        e.hierarchy = !e.hierarchy;
        break;
    case Fullscreen:
        e.fullscreen = !e.fullscreen;
        e.recenter = true;
        break;
    case Diagnostics:
        e.diagnostics = !e.diagnostics;
        break;
    case OpenTimeline:
        setTimeline(e,true);
        break;
    case AddKey:
        keyCurrentPoses(e);
        break;
    case DeleteKey: {
        const ObjectMask keys = keyedObjects(e);
        remember(scene,keys,state(e));
        for (int i=0; i<MaxObjects; ++i) {
            if (keys&objectBit(i)) removeKey(scene.objects[i],findKey(scene.objects[i],e.frame));
        }
        e.redrawPoses = e.redrawView = true;
        notice(e,objectCount(keys) > 1 ? "KEYFRAMES REMOVED" : "KEYFRAME REMOVED");
        break;
    }
    }
}

static void updateMenu(Editor& e, const Input& input) {
    if (input.hit(Start)) {
        e.menu = Closed;
        return;
    }
    if (input.hit(B)) {
        if (e.menu == Add || e.menu == Mesh || e.menu == Palette) setMenu(e,Tools);
        else if (e.menu == Confirm) setMenu(e,FileMenu);
        else e.menu = Closed;
        return;
    }
    if (e.menu >= Tools && e.menu <= FileMenu) {
        if (input.step(Right)) setMenu(e,Menu(e.menu == FileMenu ? Tools : e.menu+1));
        if (input.step(Left)) setMenu(e,Menu(e.menu == Tools ? FileMenu : e.menu-1));
    }
    MenuItem list[16];
    const int count = items(e,list);
    if (!count) return;
    if (input.step(Down)) e.row = (e.row+1)%count;
    if (input.step(Up)) e.row = (e.row+count-1)%count;
    if (e.row < e.scroll) e.scroll = e.row;
    if (e.row >= e.scroll+8) e.scroll = e.row-7;
    if (input.hit(A)) {
        const MenuItem& item = list[e.row];
        if (input.additivePick && e.mode == ObjectMode && item.action == ObjectRow && item.enabled) {
            pickObjectSlot(e,item.value,true);
        } else activate(e,item);
    }
}

static void pick(Editor& e, bool additive) {
    if (!e.fullscreen && e.toolbar && e.x < 35) {
        const int row = (e.y-ToolbarButtonTop)/ToolbarButtonPitch;
        if (e.y < ToolbarButtonTop || row >= ToolbarButtonCount) return;
        constexpr Action tools[] = {MoveTool,RotateTool,ScaleTool,AddMenu,Undo,Redo};
        activate(e,{"",tools[row]});
        return;
    }
    if (!e.fullscreen && e.hierarchy && e.x >= 181) {
        int row = (e.y-32)/10;
        if (e.y < 32) {
            setMenu(e,Hierarchy);
            return;
        }
        for (int i=0; i<MaxObjects; ++i) {
            if (e.scene.objects[i].used && row-- == 0) {
                pickObjectSlot(e,i,additive);
                if (!additive) e.recenter = true;
                return;
            }
        }
        return;
    }
    if (e.mode == ObjectMode) {
        pickObjectSlot(e,pickObject(e.scene,e.x,e.y),additive);
        return;
    }
    const Selection found = pickMesh(e.scene,e.mode,e.x,e.y);
    if (found.index < 0) return;
    e.redrawPanels = e.redrawView = true;
    if (e.mode != VertexMode || e.selection.index < 0) e.selection = found;
    else if (found.index == e.selection.index) {
        e.selection.index = e.selection.second;
        e.selection.second = -1;
    } else e.selection.second = found.index == e.selection.second ? -1 : found.index;
}

static bool cameraInput(Editor& e, const Input& input, int dx, int dy) {
    const int elapsed = clamp(input.elapsed,1,4);
    if (input.modifiers == (L|R)) {
        if (dy) { zoom(e.scene.camera,dy); e.redrawView = true; }
    } else if (input.modifiers&L) {
        if (dx || dy) { orbit(e.scene.camera,dx*elapsed,dy*elapsed); e.redrawView = true; }
    } else if (input.modifiers&R) {
        if (dx || dy) { pan(e.scene.camera,dx*elapsed,dy*elapsed); e.redrawView = true; }
    } else {
        return false;
    }
    return true;
}

static int horizontal(const Input& input) {
    const unsigned direction = input.held | input.pressed;
    return int(bool(direction&Right))-int(bool(direction&Left));
}

static int vertical(const Input& input) {
    const unsigned direction = input.held | input.pressed;
    return int(bool(direction&Up))-int(bool(direction&Down));
}

static void showFrame(Editor& e, int frame) {
    if (frame == e.frame) return;
    e.frame = frame;
    for (const Object& object : e.scene.objects) {
        if (object.used && !object.hidden && object.keyCount > 1) {
            e.redrawPoses = e.redrawView = true;
            break;
        }
    }
}

static void updateTimeline(Editor& e, const Input& input) {
    if (input.hit(B)) {
        setTimeline(e,false);
        return;
    }
    if (input.hit(Start)) {
        e.playing = false;
        setMenu(e,Animation);
        return;
    }
    if (input.hit(A)) {
        e.playing = !e.playing;
        e.playedAt = e.now;
        return;
    }
    if (input.hit(Select)) {
        e.playing = false;
        keyCurrentPoses(e);
        return;
    }
    if (e.playing) {
        const unsigned steps = (e.now-e.playedAt)/AnimationTicksPerFrame;
        e.playedAt += steps*AnimationTicksPerFrame;
        showFrame(e,(e.frame+steps)%AnimationFrames);
    }
    if (cameraInput(e,input,horizontal(input),vertical(input))) return;
    const int scrub = int(input.step(Right))-int(input.step(Left));
    if (scrub) {
        e.playing = false;
        showFrame(e,clamp(e.frame+scrub,0,AnimationFrames-1));
    }
    const int direction = int(input.step(Down))-int(input.step(Up));
    if (!direction) return;
    for (int i=1; i<=MaxObjects; ++i) {
        const int activeSlot = e.scene.active >= 0 ? e.scene.active : (direction > 0 ? -1 : 0);
        const int slot = (activeSlot+i*direction+MaxObjects*2)%MaxObjects;
        const Object& object = e.scene.objects[slot];
        if (!object.used || object.hidden) continue;
        if (slot != e.scene.active) chooseObject(e,slot);
        break;
    }
}

void update(Editor& e, Input input) {
    e.now = input.time;
    if (e.toast && int(e.now-e.toastUntil) >= 0) e.toast = nullptr;
    if (e.modal.active) {
        updateTransform(e,input);
        return;
    }
    if (e.menu != Closed) {
        updateMenu(e,input);
        return;
    }
    if (e.timeline) {
        updateTimeline(e,input);
        return;
    }
    if (input.hit(Start)) {
        setMenu(e,Tools);
        return;
    }
    if (input.hit(Select)) {
        if (visible(e)) setMode(e,e.mode == ObjectMode ? e.lastMesh : ObjectMode);
        else notice(e,active(e) ? "SHOW OBJECT TO EDIT" : "SELECT AN OBJECT TO EDIT");
        return;
    }
    if (input.hit(B)) {
        if (e.mode == ObjectMode) chooseObject(e,-1);
        else {
            e.redrawPanels = e.redrawView = true;
            e.selection = {};
        }
        return;
    }
    if (input.hit(A)) {
        pick(e,input.additivePick);
        return;
    }
    const int dx = horizontal(input), dy = vertical(input);
    if (!cameraInput(e,input,dx,dy) && (dx || dy)) {
        const int step = input.age > 16 ? 3*clamp(input.elapsed,1,4) : 2;
        e.x = clamp(e.x+dx*step,2,237);
        e.y = clamp(e.y-dy*step,e.fullscreen ? 2 : 18,e.fullscreen ? FullscreenCursorBottom : 136);
    }
}

} // namespace nano
