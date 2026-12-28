#include "shared/core/build_config.h"

#define SOKOL_NO_ENTRY

// Keeps the app's debug build independent of Sokol's optional validation layer.
#if DEBUG_BUILD && !defined(NDEBUG)
#define NDEBUG
#define LWE_RESTORE_NDEBUG
#endif

#define SOKOL_IMPL
#define SOKOL_VULKAN
#define SOKOL_LOG_IMPL
#define SOKOL_ARGS_IMPL
#include "sokol_app.h"
#include "sokol_args.h"
#include "sokol_gfx.h"
#include "sokol_glue.h"

#ifdef LWE_RESTORE_NDEBUG
#undef NDEBUG
#undef LWE_RESTORE_NDEBUG
#endif

#define SOKOL_IMGUI_IMPL

#include "imgui.h"
// sokol_imgui must live in a C++ file to use the C++ ImGui API

// Dear ImGui 1.92.9 renamed CmdListsCount, which this Sokol backend still reads.
#define CmdListsCount CmdLists.Size
#include "util/sokol_imgui.h"
#undef CmdListsCount

#include "sokol_log.h"
#include "sokol_time.h"

#undef SOKOL_IMPL
#undef SOKOL_GFX_IMPL
#undef SOKOL_APP_IMPL
#undef SOKOL_LOG_IMPL
#undef SOKOL_ARGS_IMPL
#undef SOKOL_IMGUI_IMPL
#undef SOKOL_GLUE_IMPL
#undef SOKOL_TIME_IMPL
#undef SOKOL_NO_ENTRY

// Order matters: sokol_bgra_blit.inl calls blitImportedSurface(), which sokol_zero_copy_blit.inl defines.
// clang-format off
#include "sokol_debug_labels.inl"
#include "sokol_gpu_timing.inl"
#include "sokol_readback.inl"
#include "sokol_ycbcr_pipeline.inl"
#include "sokol_zero_copy_blit.inl"
#include "sokol_bgra_blit.inl"
// clang-format on

extern "C" void lwe_vk_wait_idle(void) {
    if (sg_isvalid() && _sg.vk.dev != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(_sg.vk.dev);
    }
}
