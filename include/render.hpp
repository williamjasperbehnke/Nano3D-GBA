#pragma once

#include "bitmap.hpp"
#include "model.hpp"

namespace nano {

struct RenderStats {
    int vertices, faces, triangles, drawn, objects;
};

void prepareGeometry(const Scene& scene, bool topology = true);
void frameProjectPreview(Scene& scene, draw::Rect viewport);
RenderStats render(const Scene& scene, draw::Rect viewport, Mode mode, Selection selected,
                   ObjectMask objects, bool gizmoVisible, int gizmoAxis, Transform gizmoTool);
int pickObject(const Scene& scene, int x, int y);
Selection pickMesh(const Scene& scene, Mode mode, int x, int y);
void centerCursor(const Scene& scene, Mode mode, Selection selection, int& x, int& y);
void orbit(Camera& camera, int dx, int dy);
void pan(Camera& camera, int dx, int dy);
void zoom(Camera& camera, int step);
int renderBytes();

} // namespace nano
