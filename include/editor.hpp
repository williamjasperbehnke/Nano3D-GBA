#pragma once

#include "history.hpp"
#include "input.hpp"
#include "render.hpp"

namespace nano {

constexpr int ToolbarButtonTop = 33;
constexpr int ToolbarButtonPitch = 16;
constexpr int ToolbarButtonCount = 6;
constexpr int CrosshairRadius = 5;
constexpr int FullscreenFooterTop = draw::Height-11;
constexpr int FullscreenCursorBottom = FullscreenFooterTop-CrosshairRadius-1;

enum Action : uint8_t {
    MoveTool, RotateTool, ScaleTool, AddMenu, Duplicate, DeleteTool, MeshMenu, Extrude, Subdivide,
    Merge, ColorMenu, Undo, Redo, Center, Load, Save, NewEmpty, Solid, Projection,
    GridToggle, AxesToggle, ToolbarToggle, HierarchyToggle, Fullscreen, Diagnostics, ObjectRow, ToggleHidden, PrimitiveRow,
    ModeRow, ColorRow, ConfirmYes, ConfirmNo, OpenTimeline, AddKey, DeleteKey, SoundToggle,
    MusicToggle, ProjectRow, SaveToProject, LoadProject, OpenBundled, LoadBundled
};

enum Menu : uint8_t {
    Closed, Tools, Hierarchy, ViewMenu, FileMenu, Add, Mesh, Palette, Confirm, Animation,
    SaveProjectMenu, LoadProjectMenu, BundledProjectMenu
};

struct Modal {
    Object before;
    EditState state;
    Transform tool;
    int axis, amount;
    bool active, selectedAxis;
    ObjectMask objects;
    Pose original[MaxObjects];
    Pose preview[MaxObjects];
};

struct Editor {
    Scene scene;
    Modal modal;
    RenderStats stats;
    Selection selection;
    ObjectMask objects;
    const char* toast;
    unsigned toastUntil, now;
    Mode mode, lastMesh;
    Menu menu;
    Action confirm;
    Transform property;
    int row, scroll, x, y, fps;
    int project, pendingProject;
    unsigned occupiedProjects;
    bool toolbar, hierarchy, fullscreen, diagnostics, recenter, redrawView, redrawPanels;
    bool timeline, playing, redrawPoses;
    bool menuRightPending;
    bool projectBrowserDirty;
    uint8_t frame;
    unsigned playedAt;
};

struct MenuItem {
    const char* text;
    Action action;
    int value = 0;
    bool enabled = true;
};

void initEditor(Editor& editor);
void update(Editor& editor, Input input);
void paint(Editor& editor);
int items(const Editor& editor, MenuItem (&list)[16]);
const char* menuTitle(Menu menu);
const char* modeName(Mode mode);
draw::Rect viewport(const Editor& editor);

} // namespace nano
