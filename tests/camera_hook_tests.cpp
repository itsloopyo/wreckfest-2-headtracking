// SPDX-License-Identifier: MIT
// Copyright (c) 2026 itsloopyo

// The two camera detours, driven by stand-ins for the engine functions they
// replace. Compiles the production translation unit into itself, since the
// detours are private to it.

#include "camera_hook.cpp"

#include "test_support.h"

#include <array>
#include <cstdio>
#include <vector>

namespace {

int g_composed = 0;

}  // namespace

namespace wf2_ht {

// Stands in for the mod: adds one to the first float, so a pose composed twice
// is told from one composed once.
bool ApplyTrackingToCameraTransform(float* transform) {
    ++g_composed;
    transform[0] += 1.0f;
    return true;
}

namespace {

using wf_test::Check;

constexpr unsigned kTransform = 0x10;
constexpr unsigned kRenderCameraAt = 0x100;
constexpr unsigned kViewportAt = 0x200;

alignas(16) std::array<std::uint8_t, 0x300> g_view_manager{};

float* TransformAt(unsigned camera) {
    return reinterpret_cast<float*>(g_view_manager.data() + camera + kTransform);
}

bool g_has_viewports = false;
bool g_derives_twice = false;
float g_render_seen_by_update = 0.0f;
std::vector<float> g_derived_from;

void __fastcall EngineViewMatrix(void* camera) {
    g_derived_from.push_back(*reinterpret_cast<float*>(static_cast<std::uint8_t*>(camera) + kTransform));
}

// The December 2026 order: the render camera's derivation, then a viewport
// copies its transform and goes through the same derivation.
void __fastcall EngineUpdate(void* view_manager, void*) {
    auto* vm = static_cast<std::uint8_t*>(view_manager);
    g_render_seen_by_update = *TransformAt(kRenderCameraAt);
    ViewMatrixDetour(vm + kRenderCameraAt);
    if (g_derives_twice) ViewMatrixDetour(vm + kRenderCameraAt);
    if (!g_has_viewports) return;
    std::memcpy(TransformAt(kViewportAt), TransformAt(kRenderCameraAt), 64);
    ViewMatrixDetour(vm + kViewportAt);
}

void Frames(bool viewports) {
    g_view_manager.fill(0);
    g_injected_camera = nullptr;
    g_has_viewports = viewports;
    g_composed = 0;
    *TransformAt(kRenderCameraAt) = 5.0f;
    for (int frame = 0; frame < 3; ++frame) {
        g_derived_from.clear();
        ViewManagerUpdateDetour(g_view_manager.data(), nullptr);
        Check(g_render_seen_by_update == 5.0f, "the engine's update starts from the clean transform");
        Check(*TransformAt(kRenderCameraAt) == 6.0f, "the pose stays in the render camera for the frame, once");
        Check(g_derived_from.size() == (viewports || g_derives_twice ? 2u : 1u) && g_derived_from[0] == 6.0f,
              "the render camera's view matrix is derived from the pose");
        if (viewports) Check(g_derived_from.back() == 6.0f, "the viewport's view matrix carries the pose it copied, not a second one");
    }
    Check(g_composed == 3, "the pose is composed once a frame");
}

}  // namespace

void RunCameraHookTests() {
    g_world_transform_offset = kTransform;
    g_render_camera_offset = kRenderCameraAt;
    g_original_view_manager_update = &EngineUpdate;
    g_original_view_matrix = &EngineViewMatrix;

    std::printf("An update that derives the render camera's view matrix alone\n");
    Frames(false);
    std::printf("An update that goes on to another viewport's camera\n");
    Frames(true);

    std::printf("An update that derives the render camera's view matrix twice\n");
    g_derives_twice = true;
    Frames(false);
    g_derives_twice = false;

    std::printf("A derivation outside the view manager's update\n");
    const float before = *TransformAt(kRenderCameraAt);
    ViewMatrixDetour(g_view_manager.data() + kRenderCameraAt);
    Check(*TransformAt(kRenderCameraAt) == before && g_composed == 3, "composes nothing");
}

}  // namespace wf2_ht

int main() {
    std::printf("Wreckfest 2 head tracking - camera hook tests\n");
    wf2_ht::RunCameraHookTests();
    return wf_test::Summary("camera hook");
}
