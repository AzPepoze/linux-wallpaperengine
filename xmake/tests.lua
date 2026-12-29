-- ---------------------------------------------------------------------------
-- Unit tests
-- ---------------------------------------------------------------------------
-- Plain-main unit checks. None build by default: `xmake build <name>` builds one, `xmake test` builds and runs them all.
-- Each takes its own source list so it links only what it exercises.
local sources = lwe_sources
local lists = sources.lists
local joinFiles = sources.joinFiles

local function add_test(name, files, packages, syslinks)
    target(name)
        set_kind("binary")
        set_default(false)
        set_group("tests")
        set_rundir("$(projectdir)")
        set_warnings("all", "extra")
        add_rules("lwe.common", "lwe.debug_define")
        if packages then add_packages(table.unpack(packages)) end
        if syslinks then add_syslinks(table.unpack(syslinks)) end
        add_files(table.unpack(sources.projectFiles(files)))
        add_tests("default")
    target_end()
end

add_test("tests", joinFiles({"tests/tex_video_detect_test.cpp"}, lists.texDecoder,
                            {"src/shared/core/logger.cpp", "src/shared/core/vfs.cpp"}),
         {"lz4", "stb"})

add_test("alpha_tests", {"tests/alpha_curve_test.cpp", "src/wallpaper/2d/alpha_curve.cpp",
                         "src/wallpaper/2d/animation_curve.cpp"})

add_test("cli_tests", {"tests/cli_args_test.cpp", "src/app/cli_args.cpp",
                         "src/wallpaper/transition/transition_catalog.cpp", "src/shared/core/debug_mode.cpp"}, {"cjson"})
add_test("debug_mode_tests", {"tests/debug_mode_test.cpp", "src/shared/core/debug_mode.cpp"})
add_test("backend_select_tests", {"tests/backend_select_test.cpp", "src/app/platform/backend_select.cpp"})
add_test("gnome_extension_tests", {"tests/gnome_extension_test.cpp", "src/app/platform/gnome_extension.cpp",
                                 "src/app/platform/backend_select.cpp", "src/shared/core/logger.cpp"}, {"cjson"})
add_test("capture_options_tests", {"tests/capture_options_test.cpp", "src/capture/capture_options.cpp"})
add_test("capture_schedule_tests", {"tests/capture_schedule_test.cpp", "src/capture/capture_schedule.cpp", "src/capture/capture_options.cpp"})
add_test("capture_output_tests", {"tests/capture_output_test.cpp", "src/capture/capture_output.cpp"}, {"cjson"})

add_test("frame_rate_tests", {"tests/frame_rate_test.cpp", "src/app/frame_rate.cpp"})
add_test("effect_resolution_tests", {"tests/effect_resolution_test.cpp"})
add_test("puppet_margins_tests", {"tests/puppet_margins_test.cpp"})
add_test("resolution_tests", {"tests/resolution_test.cpp"})
add_test("antialias_tests", {"tests/antialias_test.cpp"})
add_test("downscale_tests", {"tests/downscale_test.cpp"})
add_test("texture_resize_tests", {"tests/texture_resize_test.cpp", "src/shared/assets/texture_resize.cpp"})
add_test("tex_mips_tests", joinFiles({"tests/tex_mips_test.cpp"}, lists.texDecoder,
                                     {"src/shared/core/logger.cpp", "src/shared/core/vfs.cpp"}),
         {"lz4", "stb"})
add_test("content_bounds_tests", {"tests/content_bounds_test.cpp"})
add_test("gpu_timing_tests", {"tests/gpu_timing_test.cpp"})
add_test("performance_profile_tests", {"tests/performance_profile_test.cpp",
    "src/shared/graphics/backend/performance_profile.cpp", "src/shared/core/logger.cpp"})

add_test("web_devtools_tests", {"tests/web_devtools_test.cpp", "src/shared/core/web_devtools.cpp"})

add_test("web_renderer_tests", {"tests/web_renderer_shared_test.cpp", "src/wallpaper/web/web_renderer_shared.cpp",
                                "src/wallpaper/web/web_dmabuf_ipc.cpp"})

add_test("flag_config_tests", {"tests/flag_config_test.cpp", "src/app/flag_config.cpp",
                               "src/shared/core/config_json.cpp", "src/shared/core/logger.cpp"}, {"cjson"})

add_test("live_fields_tests", {"tests/live_fields_test.cpp", "src/wallpaper/live_fields.cpp"}, {"cjson"})

add_test("cli_json_tests", {"tests/cli_json_test.cpp", "src/app/cli_json.cpp", "src/app/cli_args.cpp",
                            "src/wallpaper/transition/transition_catalog.cpp", "src/shared/core/debug_mode.cpp"}, {"cjson"})

add_test("cli_options_tests", {"tests/cli_options_test.cpp", "src/app/cli_options.cpp", "src/app/cli_args.cpp", "src/shared/core/user_message.cpp",
                               "src/wallpaper/transition/transition_catalog.cpp", "src/shared/core/debug_mode.cpp",
                               "src/app/flag_config.cpp", "src/app/platform/layer_options.cpp",
                               "src/app/platform/backend_select.cpp", "src/app/platform/pointer/pointer_source.cpp",
                               "src/capture/capture_options.cpp", "src/shared/core/config_json.cpp",
                               "src/shared/core/logger.cpp"}, {"cjson"})

add_test("layer_tests", {"tests/layer_options_test.cpp", "src/app/platform/layer_options.cpp"})

add_test("pointer_input_tests", {"tests/pointer_input_test.cpp", "src/wallpaper/2d/input/pointer_input.cpp"})
add_test("text_raster_tests", {"tests/text_raster_test.cpp", "src/wallpaper/2d/layers/text/text_raster.cpp",
                               "src/wallpaper/2d/layers/text/font_repository.cpp", "src/shared/core/logger.cpp",
                               "src/shared/core/vfs.cpp"},
         {"stb"}, {"pthread"})

add_test("particle_data_tests", {"tests/particle_data_test.cpp", "src/wallpaper/2d/layers/particle/particle_parser.cpp"},
         {"cjson", "linmath.h"})
add_test("particle_simulation_tests", {"tests/particle_simulation_test.cpp",
                                       "src/wallpaper/2d/layers/particle/particle_simulation.cpp",
                                       "src/wallpaper/2d/layers/particle/particle_spawner.cpp",
                                       "src/wallpaper/2d/layers/particle/particle_parser.cpp"},
         {"sokol", "cjson", "linmath.h"})
add_test("media_thumbnail_texture_tests", {"tests/media_thumbnail_texture_test.cpp",
                                         "src/shared/media/media_thumbnail_texture.cpp"}, {"sokol"})
add_test("readback_pixels_tests", {"tests/readback_pixels_test.cpp"}, {"sokol"})

add_test("scene_script_tests", joinFiles({"tests/scene_script_test.cpp"}, lists.scriptEngine,
                                         {"src/shared/core/logger.cpp"}),
         {"quickjs"})

add_test("script_manifest_tests", joinFiles({"tests/script_manifest_test.cpp"}, lists.scriptEngine,
                                            {"src/shared/core/logger.cpp"}),
         {"quickjs"})

add_test("mdl_tests", {"tests/mdl/*.cpp", "src/wallpaper/2d/puppet/mdl_parser.cpp",
                       "src/wallpaper/2d/puppet/mdl_mesh.cpp", "src/wallpaper/2d/puppet/puppet_pose.cpp",
                       "src/wallpaper/2d/tree/scene_tree.cpp"},
         {"linmath.h"})

add_test("static_model_tests", {"tests/static_model_test.cpp", "src/wallpaper/2d/camera/perspective_camera.cpp",
                                "src/wallpaper/2d/layers/model/static_mesh.cpp",
                                "src/wallpaper/2d/layers/model/model_material.cpp",
                                "src/wallpaper/user_properties.cpp", "src/shared/core/vfs.cpp",
                                "src/shared/core/logger.cpp"},
         {"linmath.h", "sokol", "cjson"})

add_test("shader_tests", {"tests/shader_preprocess_test.cpp", "src/shared/graphics/shader/shader_processor.cpp",
                          "src/shared/graphics/shader/shader_processor_metadata.cpp",
                          "src/shared/graphics/shader/shader_preprocessor_fix.cpp",
                          "src/shared/graphics/shader/shader_vector_rewrite.cpp",
                          "src/shared/graphics/shader/shader_vector_rewrite_args.cpp",
                          "src/shared/graphics/shader/shader_vector_rewrite_infer.cpp",
                          "src/shared/graphics/shader/shader_swizzle_rewrite.cpp", "src/shared/core/vfs.cpp",
                          "src/shared/core/logger.cpp", "src/shared/core/disk_cache.cpp"},
         {"sokol"})

add_test("vulkan_source_tests", {"tests/vulkan_source_test.cpp", "src/shared/graphics/shader/shader_vulkan_source.cpp",
                                  "src/shared/core/logger.cpp", "src/shared/core/disk_cache.cpp"},
         {"sokol"})

add_test("uniform_layout_tests", {"tests/uniform_layout_test.cpp", "src/shared/graphics/shader/shader_uniform_layout.cpp",
                                  "src/shared/core/logger.cpp"},
         {"sokol"})
add_test("spirv_varyings_tests", {"tests/spirv_varyings_test.cpp", "src/shared/graphics/shader/spirv_varyings.cpp"})
target("vulkan_source_tests")
    add_rules("lwe.slang")
target_end()

add_test("project_tests", {"tests/project_info_test.cpp", "src/wallpaper/project_info.cpp",
                           "src/wallpaper/video/video_properties.cpp", "src/shared/core/vfs.cpp",
                           "src/shared/core/logger.cpp"},
         {"cjson"})

add_test("vfs_package_tests", {"tests/vfs_package_test.cpp", "src/shared/core/vfs.cpp",
                                "src/shared/core/logger.cpp"})

add_test("asset_provider_tests", {"tests/asset_provider_test.cpp", "src/shared/assets/providers/asset_provider.cpp",
                                  "src/shared/core/vfs.cpp", "src/shared/core/logger.cpp"})

add_test("user_properties_tests", {"tests/user_properties_test.cpp", "src/wallpaper/user_properties.cpp",
                                   "src/wallpaper/project_info.cpp", "src/wallpaper/video/video_properties.cpp",
                                   "src/shared/core/vfs.cpp", "src/shared/core/logger.cpp"},
         {"cjson"})

add_test("property_listing_tests", {"tests/property_listing_test.cpp", "src/wallpaper/property_listing.cpp",
                                    "src/wallpaper/user_properties.cpp", "src/wallpaper/project_info.cpp",
                                    "src/wallpaper/video/video_properties.cpp", "src/shared/core/vfs.cpp",
                                    "src/shared/core/logger.cpp"},
         {"cjson"})

add_test("scene_parser_tests", joinFiles({"tests/scene_parser_test.cpp", "src/app/package_extractor.cpp", "src/shared/core/user_message.cpp",
                                          "src/shared/assets/unpack.cpp", "src/wallpaper/project_info.cpp",
                                          "src/wallpaper/video/video_properties.cpp"},
                                         lists.sceneParser,
                                         {"src/wallpaper/user_properties.cpp", "src/shared/core/utils.cpp",
                                          "src/shared/core/config_json.cpp",
                                          "src/shared/core/vfs.cpp", "src/shared/core/logger.cpp"}),
         {"cjson"})

add_test("video_tests", {"tests/video_test.cpp", "src/wallpaper/video/video_properties.cpp"}, {"cjson"})

add_test("media_tests", {"tests/media_source_test.cpp", "src/shared/assets/media/media_source.cpp",
                         "src/shared/core/vfs.cpp", "src/shared/core/logger.cpp"},
         has_config("portable") and {"lwe-ffmpeg"} or {"pkgconfig::libavformat", "pkgconfig::libavutil"})
if has_config("portable") then
    -- Links the static LGPL-3.0 FFmpeg, same as the engine target (xmake/engine.lua).
    target("media_tests")
        set_license("GPL-3.0")
        set_policy("check.target_package_licenses", false)
    target_end()
end

add_test("animation_timelines_tests", {"tests/animation_timelines_test.cpp",
                                       "src/wallpaper/2d/animation/animation_timelines.cpp",
                                       "src/wallpaper/2d/animation_curve.cpp"})

add_test("transition_catalog_tests", {"tests/transition_catalog_test.cpp",
                                      "src/wallpaper/transition/transition_catalog.cpp"})

add_test("transition_audio_tests", {"tests/transition_audio_test.cpp",
                                    "src/wallpaper/transition/transition_audio.cpp",
                                    "src/wallpaper/transition/transition_catalog.cpp"})

add_test("wallpaper_instance_tests", {"tests/wallpaper_instance_test.cpp", "src/wallpaper/wallpaper_instance.cpp",
                                      "src/wallpaper/user_properties.cpp", "src/shared/core/vfs.cpp",
                                      "src/shared/core/logger.cpp"},
         {"cjson", "sokol", "vulkan-headers", "linmath.h"})

add_test("prepared_load_tests", {"tests/prepared_load_test.cpp"})

add_test("audio_engine_tests", {"tests/audio_engine_test.cpp", "src/shared/audio/audio_engine.cpp", "src/shared/core/user_message.cpp",
                                "src/shared/audio/miniaudio_impl.cpp", "src/shared/audio/audio_engine_device.cpp",
                                "src/shared/audio/audio_engine_stream.cpp", "src/shared/audio/audio_engine_spectrum.cpp",
                                "src/shared/audio/ogg_decoder.cpp", "src/shared/core/vfs.cpp",
                                "src/shared/core/logger.cpp"},
         {"miniaudio", "lz4", "stb"}, {"dl", "m", "pthread"})

add_test("intro_zoom_tests", {"tests/intro_zoom_test.cpp"})

add_test("camera_path_tests", {"tests/camera_path_test.cpp", "src/wallpaper/2d/camera/camera_path.cpp"})

add_test("ogg_decoder_tests", {"tests/ogg_decoder_test.cpp", "src/shared/audio/ogg_decoder.cpp"}, {"stb"})

add_test("control_protocol_tests", {"tests/control_protocol_test.cpp", "src/app/control/control_protocol.cpp",
                                    "src/wallpaper/transition/transition_catalog.cpp"}, {"cjson"})

add_test("global_pointer_tests", {"tests/global_pointer_test.cpp", "src/app/platform/pointer/global_pointer.cpp",
                                 "src/app/platform/pointer/exact_pointer.cpp",
                                 "src/app/platform/pointer/hyprland_pointer.cpp",
                                 "src/app/platform/pointer/evdev_pointer.cpp",
                                 "src/app/platform/pointer/pointer_source.cpp",
                                 "src/app/platform/x11_desktop/x11_desktop_loader.cpp",
                                 "src/shared/core/plugin.cpp", "src/shared/core/user_message.cpp", "src/shared/core/logger.cpp"}, {"cjson"})

add_test("hyprland_pointer_tests", {"tests/hyprland_pointer_test.cpp", "src/app/platform/pointer/hyprland_pointer.cpp",
                                   "src/shared/core/logger.cpp"}, {"cjson"})

add_test("control_endpoint_tests", {"tests/control_endpoint_test.cpp", "src/app/control/control_endpoint.cpp"})

add_test("control_socket_tests", {"tests/control_socket_test.cpp", "src/app/control/control_server.cpp",
                                  "src/app/control/control_client.cpp", "src/app/control/control_protocol.cpp",
                                  "src/app/control/control_endpoint.cpp",
                                  "src/wallpaper/transition/transition_catalog.cpp"}, {"cjson"})

add_test("control_command_tests", {"tests/control_command_test.cpp", "src/app/control/control_command.cpp",
                                  "src/app/control/control_client.cpp", "src/app/control/control_protocol.cpp",
                                  "src/app/control/control_endpoint.cpp", "src/shared/core/logger.cpp",
                                  "src/wallpaper/transition/transition_catalog.cpp"}, {"cjson"})

add_test("transition_cli_tests", {"tests/transition_cli_test.cpp",
                                  "src/wallpaper/transition/transition_catalog.cpp"})

add_test("media_session_tests", {"tests/media_session_test.cpp", "src/shared/media/thumbnail_colors.cpp",
                                 "src/shared/media/mpris_metadata.cpp", "src/shared/core/logger.cpp"}, {"stb"})

add_test("plugin_loader_tests", {"tests/plugin_loader_test.cpp", "src/shared/core/plugin.cpp", "src/shared/core/user_message.cpp", "src/shared/core/logger.cpp"})

add_test("media_events_tests", joinFiles({"tests/media_events_test.cpp"}, lists.scriptEngine,
                                         {"src/wallpaper/2d/script/media_events.cpp",
                                          "src/shared/media/mpris_loader.cpp", "src/shared/core/plugin.cpp", "src/shared/core/user_message.cpp",
                                          "src/shared/core/logger.cpp"}),
         {"quickjs"})
