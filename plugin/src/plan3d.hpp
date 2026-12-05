#pragma once
// The Places page's 3D view of a room (plan3d.cpp): the cell's precombined rooms in the game's
// UI 3D renderer, a camera turned and zoomed from the page, the crew's things marked on it.

#include <cstdint>
#include <string>
#include <vector>

namespace Scaleform::GFx {
class Movie;
}

namespace dplc::plugin::plan3d {

// Opens the room behind door `a_door` of the place last drawn on the Places page (or room
// `a_cell` when a_door < 0), drawn in the stage rectangle x0, y0, x1, y1 of `a_movie`.
// Main thread. Returns "" when shown, else why not (shown to the player).
std::string Open(Scaleform::GFx::Movie* a_movie, int a_door, std::uint32_t a_cell, float a_x0, float a_y0, float a_x1, float a_y1);
void Close();
bool IsOpen();
// Turns (degrees), zooms (factor) and pans (screen fractions) the camera.
void Camera(float a_dYaw, float a_dPitch, float a_zoom, float a_panX, float a_panY);
// Steps the cut through the floors: +1 shows a floor more, -1 one less, 0 one fewer and then all again.
void Floors(int a_step);
// The things' marks: per thing [u, v (0..1 across / down the view), shown (0/1), kind, state],
// state 0 to do, 1 the crew's job now, 2 back, 3 left, 4 ordered first.
std::vector<float> Marks();
// The room's name and "floor n of m".
std::string Caption();

// For the page (Papyrus): the place the plan shows; the thing i of the open room as
// [kind, ordinal, state]; the doors of a place for its plan.
void SetPlanSite(const std::string& a_site);
const std::string& PlanSite();
std::vector<int> Thing(int a_index);
int ThingCount();
// Opens the room behind door `a_door` of the plan's place for the command window (the box read
// from its root1.insideX0..Y1) and drives it each frame from the window's values (plan3d.cpp).
// Main thread. "" when shown, else why not.
std::string OpenFromPage(int a_door);
// The plan's place's outside in 3D (its own ground in full detail, the land round it).
std::string OpenOutsideFromPage();
bool IsOutside();
// The place of the view open ("" none).
std::string ViewSite();
// Console: a part of the view on / off (deferred, viewport, terrain, lights, copies, probe; meshes = count).
std::string Option(const std::string& a_name, int a_value);
// Console: models shown as copies on / off.
void FlipClone();
// Console: flips the camera rotation's layout if it turns the wrong way in game.
void FlipTranspose();
// F4SE Scaleform: the page's functions (f4se.plugins.DPLC.*).
void RegisterScaleform();

}  // namespace dplc::plugin::plan3d
