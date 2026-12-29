# Feature details

Full list of what works and what is missing, item by item. For the short version, see [Features](features.md).

What Linux Wallpaper Engine can and cannot do compared with Wallpaper Engine on Windows.

> **Keep this file up to date.** Any change that adds, fixes, removes or breaks behaviour must update the matching entry in the same commit. A partial feature is never left as a bare "partial": list what works and what is missing underneath it. If a feature is not listed, add it.

Legend:

- [x] Supported
- [-] Partial: the nested bullets say exactly what works and what does not
- [ ] Not supported

"Supported" means it is implemented and used; pixel-exact output against the Windows renderer is not guaranteed. Anything marked *unverified* was read from code or notes but not checked against a real wallpaper.

Related: [wallpaper-engine-assets.md](wallpaper-engine-assets.md) lists what the Wallpaper Engine install provides and how this project uses it.

## Contents

- [Wallpaper types](#wallpaper-types)
- [Wallpaper switching and transitions](#wallpaper-switching-and-transitions)
- [Projects and packages](#projects-and-packages)
- [Scene layers](#scene-layers)
- [Camera and parallax](#camera-and-parallax)
- [Image effects and shaders](#image-effects-and-shaders)
- [Bloom and HDR](#bloom-and-hdr)
- [Anti-aliasing](#anti-aliasing)
- [Particles](#particles)
- [Animations](#animations)
- [Puppet warp](#puppet-warp)
- [Lighting and 3D](#lighting-and-3d)
- [User properties](#user-properties)
- [Audio](#audio)
- [Media integration](#media-integration)
- [SceneScript](#scenescript)
- [Interaction](#interaction)
- [Textures and asset formats](#textures-and-asset-formats)
- [Platform, command line and tooling](#platform-command-line-and-tooling)
- [Performance settings](#performance-settings)
- [RGB hardware](#rgb-hardware)

## Wallpaper types

- [-] Scene wallpapers
  - Works
    - Image, particle, text and sound layers, layer hierarchy, effects, bloom/HDR, camera parallax, camera shake and camera-path zoom/pan
    - Static 3D model objects (see [Lighting and 3D](#lighting-and-3d))
    - Property scripts on image alpha and text
  - Missing
    - Light layers, skinned 3D models, perspective image layers
    - Most SceneScript APIs (see [SceneScript](#scenescript))
- [-] Video wallpapers
  - Works
    - Container detection for mp4, webm, mkv, avi, mov and wmv, with looping
    - FFmpeg software decoding, VA-API hardware decoding, and an automatic software fallback; the chosen decode path (zero-copy, CPU copy or software) is logged at startup
    - The VA-API driver opens on a worker thread while the graphics start, only when the first wallpaper has a video
    - GPU-native VA-API / DMA-BUF video textures, including on layer-shell surfaces, with a guarded fallback when the import fails
    - Playback rate, volume and fit (fit / fill) read from the `project.json` defaults
    - Embedded audio track, muted by the silent flags
    - Pauses while the window is iconified or suspended
    - Streams from disk by default; `--video-ram` keeps one shared copy in RAM
    - Videos embedded in `.tex` files, including ones inside a memory-mapped package
  - Missing
    - Live editing of video properties (defaults only)
    - Playback controls beyond the above
- [-] Web wallpapers (experimental; enabled automatically when Qt6 WebEngine is installed, disable with `xmake f --web=n`)
  - Works
    - HTML, CSS, JavaScript and local web assets, in a separate renderer process (Qt WebEngine) that talks to the app over a Unix socket
    - Frames stream to the engine with automatic fallback: a zero-copy DMA-BUF the engine samples directly, else an offscreen render-control target with asynchronous readback, else an in-process widget grab
    - `--web-transport auto|dma-buf|off-screen|snapshot` (or the `web_transport` key in `config.json`) selects the transport; the CLI flag overrides the config
    - Sends the `project.json` user properties (defaults) to the page as JSON
    - Pausing freezes the page: it is hidden, muted and set to Qt's Frozen lifecycle state (no scripts, timers, animation or sound); resuming restores the active state and the earlier mute state
  - Missing
    - Not built by default; without the flag a web wallpaper fails to load
    - File and directory properties, live property changes
    - Audio visualization API (silence only) and media integration API (no-op listeners)
    - RGB API, user-configurable FPS API, web video playback
- [ ] Application wallpapers (the project type is rejected)

## Wallpaper switching and transitions

- [x] Runtime switching: a running instance loads a new wallpaper in place, in the same window or layer surface
- [x] Wallpaper Engine transition shaders, loaded from the install (`assets/shaders/HLSL/dx11playlisttransition.*`), covering the full `FADEEFFECT` set 0-26: fade, mosaic, diffuse, horizontal/vertical slide, horizontal/vertical fade, clouds, burnt paper, circular, zipper, door, lines, zoom, drip, pixelate, bricks, paint, fade to black, twister, black hole, crt, radial wipe, glass shatter, bullets, ice and boilover
- [x] `none` (hard cut) and `random` (one effect picked per switch), with a configurable duration (`--transition`, `--transition-duration`, default `fade` / 1000 ms)
- [x] Audio crossfade: the outgoing wallpaper's audio fades out while the incoming wallpaper's fades in, driven by the transition progress. Scene sound layers crossfade; video/web audio is assigned to the same group but still cuts at the swap (fixed when per-instance retention lands in P2)
- [x] Transition mode (`--transition-mode`, config `transition_mode`, default `freeze`)
  - `freeze` holds the outgoing wallpaper's last frame for the transition; `continue` steps and renders the outgoing wallpaper through the transition (scene, video and web), then destroys it
  - Both modes crossfade the outgoing audio into the incoming audio
- [x] The outgoing frame is captured and held while the new wallpaper loads, so a slow load does not show a black gap; a failed load keeps the frozen frame
- [x] Live settings on switch: the control request also carries scaling (`default|fill|fit|stretch`), master volume (0-100), mute and the frame cap, applied without restarting the process
- [x] Type-agnostic: scene, video and web wallpapers all switch through the same compositor, and scene 3D model objects are included
- [-] Single-instance control
  - Works: launching with a wallpaper for a display that already runs an instance hands the switch over a Unix socket in `$XDG_RUNTIME_DIR/linux-wallpaperengine/` and exits; `--no-control` opts out
  - Works: `--pause` and `--resume` (optionally with `-r <output>`) send a control request to the running wallpapers and exit; the frame loop skips frames while paused, and audio stays silent with each sound at its position. Command line only, never from `config.json`. Exit 1 when nothing runs or every instance rejects the request
  - Missing: no explicit switch command separate from launching with a path, and no per-output targeting when a path is not the first argument
- [-] Bricks (#16) and glass shatter (#23)
  - Works: geometry generated on the CPU (falling brick quads, a tessellated shard plane) since this renderer has no geometry-shader stage
  - Missing: not yet verified pixel-for-pixel against the Windows renderer

## Projects and packages

- [x] Wallpaper project folders and standalone `.pkg` files
- [x] Dependency presets: a `project.json` with `dependency` and `preset` loads the base wallpaper from the same folder, with the preset's values applied
  - The base wallpaper must be installed beside the preset folder
- [x] `scene.pkg` handling
  - Release builds read the package in place from a memory map
  - Debug runtime extraction uses a separate `extracted/<wallpaper-id>/` directory and preserves the adjacent `project.json`
  - Memory-mapped release packages load external `project.json` from the package source directory
  - `--extract-only` uses its requested extraction directory
- [x] `scene.json` parsing, including the authored scene resolution (falls back to 1920x1080 when absent)
- [x] `project.json`: `title`, `type` (scene, video, web) and `file`; the type is inferred from the file extension when needed
- [-] `project.json` `general.properties`
  - Works
    - Video wallpapers read rate, volume and fit
    - Web wallpapers receive all properties
    - A resolver (`src/wallpaper/user_properties.*`) parses every declared property by type
    - Scene bindings resolve project defaults, saved settings and CLI overrides before parsing, including nested script properties

## Scene layers

- [-] Image layers
  - Works
    - `size`, `origin`, `scale`, `angles` (Z rotation), `alpha` (static, keyframed or script-driven), `color` tint, `visible`
    - `alignment` (the named corner or edge sits on the origin, for example `bottomleft`)
    - `parallaxDepth` per layer
    - `colorBlendMode`, `copybackground`
    - Model/material references and puppet models
  - Missing
    - X and Y rotation (angles are applied around Z only)
    - The `perspective` flag is parsed but sprites are always orthographic
    - Origin, scale, angles and color keyframe animation and scripts (only alpha is animated)
- [-] Text layers
  - Works
    - Font loading (TrueType and supported OpenType fonts through stb_truetype), default font `NotoSans-Regular.ttf` for `systemfont`
    - `pointsize`, `color`, `alpha` (including the alpha animation curve), `size`, `maxwidth`, row and width limits
    - Characters the authored font lacks (CJK track names in a Latin display font) fall back to an installed system font found through fontconfig; `kern`-table kerning is applied
    - Horizontal and vertical alignment
    - `opaquebackground`, `backgroundcolor` and `padding` are parsed and rasterized
    - Text scripts use the shared `init`, per-frame `update` and user-property lifecycle (clocks and typing animations)
    - Text canvases expand to fit current content; empty script results clear the text
    - HDR `brightness` and `backgroundbrightness`, including script changes
  - Missing
    - Dynamic screen anchoring (`anchor` is retained but not applied)
    - Scripts on text color, alpha, point size or visibility
- [x] Sound layers
  - Playback modes single, loop and random with optional min/max delay
  - Volume, mute and start-silent
- [-] Composition, fullscreen and solid layers
  - Works
    - Composition layers (`composelayer.json`), fullscreen layers (`fullscreenlayer.json`) and solid layers (`solidlayer.json`) are recognised by name
    - Effects on these layers render to an off-screen target
    - Solid layers draw a plain white texture tinted by the layer color
  - Missing
    - `projectlayer.json` and the depth-test variants are not special-cased
    - The `solid` interaction flag (click/hover target) is not parsed
- [-] Layer hierarchy and parent transforms
  - Works
    - Parent/child links with accumulated translation, rotation and scale
    - Scalar scale values, including user-property sliders, apply uniformly to all three axes
    - Nested image, text and particle placement uses accumulated parent transforms, including mirrored 2D image/text placement
    - Visibility is inherited through groups and drawable parents; children retain their own visibility
    - Direct rendering, offscreen composition and cursor hit testing use inherited visibility; hidden layers continue script updates
    - Debug hierarchy and inspector expose group visibility; text inspectors show live text and whether a parent hides the layer
    - `disablepropagation` for parallax
    - Named attachment points on puppet models that child layers follow
  - Missing
    - X/Y rotation is not applied when positioning 2D sprites
- [x] Layer blending: `colorBlendMode` 0 (normal), 1-30 through the install's `common_blending.h`, 31 (skip)
- [-] Texture animation (TEXS sprite sheets)
  - Works
    - Frame rectangles and durations, multiple atlas pages (only the current page stays resident)
  - Missing
    - Scripted playback control (`getTextureAnimation()`)
- [ ] Light layers
  - Objects of unknown kind (lights, cameras, others) become hierarchy nodes only; no layer is drawn
- [-] 3D model layers (scene `model` objects)
  - Works
    - Static `.mdl` meshes, drawn with depth in the scene's perspective camera (see [Lighting and 3D](#lighting-and-3d))
    - `reflected` models drawn in a floor mirror
  - Missing
    - Skinned `.mdl` models, lighting, shadows and fog

## Camera and parallax

- [x] Orthographic scenes with `fit` and `fill` scaling (`stretch` is accepted but behaves like `fit`)
- [x] Camera parallax: enabled flag, amount, delay and mouse influence, plus the `g_ParallaxPosition` shader uniform and the Depth Parallax effect
- [x] Camera shake: enabled, amplitude, speed and roughness
- [x] Optional opening zoom: `--intro-zoom <start>` (default 1.0 = off) eases the view from that zoom to 1.0 over `--intro-duration <seconds>` (default 4) with a smoothstep curve, starting on the first displayed frame; it multiplies the authored and script camera zoom and a resize does not restart it. Also available as the `intro_zoom` / `intro_duration` config keys
- [x] Authored camera animation and effect timelines run on scene-relative time (started on the first displayed frame) rather than application uptime
- [-] Camera paths (entry animations)
  - Works
    - Zoom curve and the X/Y origin curves of a visible camera object, in single, loop and mirror modes
    - Applied as zoom about the view centre plus a relative pan
    - A keyframed zoom replaces the camera's fixed zoom value
    - `eye`, `center` and `up` keyframes drive the 3D model camera
  - Missing
    - Origin Z and multiple paths (`queuemode`, the `paths` file)
    - Camera objects bound to a hidden user property are only honoured through their default
- [-] Perspective camera and field of view
  - Works: 3D model objects use the scene camera (`eye`, `center`, `up`) with the `general` `fov`, `nearz` and `farz`
  - Missing: 2D layers stay orthographic; the `perspective` flag on image layers is ignored
- [ ] Camera fade (parsed, not applied)
- [ ] Multiple cameras

## Image effects and shaders

Effects load from the install (see [wallpaper-engine-assets.md](wallpaper-engine-assets.md)). "Works" means the shader compiles and the pass executes.

- [-] Effect runtime
  - Works
    - `effect.json` parsing, multiple passes per effect and effect chains
    - Render targets (`fbos`) with scale factors, `_rt_FullFrameBuffer` and layer composite targets
    - Effect masks and texture inputs, constants, shader combos
    - Keyframed (animated) constants and the effect `visible` flag
  - Missing
    - Other `_rt_*` target names are untested
    - Material depth test, depth write and cull mode are not applied
    - Custom Workshop effects whose GLSL Slang rejects
- [-] Effects known to work (from testing)
  - Water Waves, Water Flow, Water Ripple
  - Shake, Foliage Sway, Iris Movement, Scroll
  - Opacity, Tint, Color Key, Blend, Blend Gradient
  - Blur, Blur Precise, Motion Blur
  - Light Shafts, God Rays, Shine
  - Depth Parallax
  - VHS, Skew, Film Grain, Perspective, Reflection, Chromatic Aberration, Twirl, Spin, Clouds, Fisheye, Local Contrast, Refraction, Swing, Shimmer, Nitro, Edge Detection, Transform
  - Known failing: some Pulse variants, Cloud Motion, Water Caustics, and Workshop effects that use GLSL constructs Slang rejects (audio bars, hue shift, auto sway, clipping mask, pixelate and others)
  - Untested: Radial Blur, X-Ray, Glitter, Fire, Advanced Fluid Simulation
- [-] Shader pipeline
  - Works
    - Wallpaper Engine GLSL preprocessing with `#include` from the install's `shaders/`
    - Rewrites for Slang: scalar/vector mismatches, out-of-range swizzles, narrowing conversions, vector width mismatches, `mix` differences, HLSL-style initializers
    - Runtime Slang compilation to SPIR-V with a persistent on-disk cache (under `$XDG_CACHE_HOME`)
    - Pointer uniforms `g_PointerPosition`, `g_PointerPositionLast` and `g_PointerState` (normalized to the output surface), which Cursor Ripple needs; its projection back into layer space assumes the layer fills the screen
    - Built-in uniforms: time, texture resolutions, `g_ParallaxPosition`, effect texture projection matrices, pointer position, ambient and skylight colors, screen size, texel size, model-view-projection, audio spectrum (16/32/64 bands)
    - Texture bindings `g_Texture0..N`; an unbound slot uses the shader's declared `"default":"util/white"` (for example an opacity mask) instead of black
    - An effect chain is skipped on frames where nothing it reads changed: same source image, same uniform values (keyframed constants are evaluated first) and no pass that reads time, pointer, parallax or audio built-ins; the previous output is reused
    - Effect chains on mostly-transparent layers (character art on a large canvas) only shade the visible region: the texture's non-transparent bounds (measured per 4x4 block for BC2/BC3) grow by how far each pass can displace content, and every pass is scissored to that. Applies only when each active pass is a resampling effect that keeps transparent texels transparent (`shake`, `waterwaves`) and the source is static
    - A `waterwaves` pass with an opacity mask on an opaque layer copies its input through and runs only over the mask's non-zero bounds, since it leaves the input untouched wherever the mask is zero
    - Layers hidden by their own flag or by an ancestor group keep running scripts and animation but skip effect chains, puppet rendering and text rasterization until they become visible
    - `--performance-profile` also reports a GPU time per layer draw and composite (`draw/<layer>`, `composite/<layer>`) next to the per-pass spans
    - Effect chains on layers authored larger than they are drawn (including puppets and multi-target effects such as shine) run at the on-screen size; shaders still see the authored size in `g_TextureNResolution`, `g_Screen` and `g_TexelSize`, so texel-offset blurs keep their look. Shaders that read the pixel position (`gl_FragCoord`, derivatives) and full-screen layers keep the full size. Puppet, model and compose layer targets follow the same setting. `--resolution native` disables the reduction, and `--resolution WxH` sizes the targets as if the output were that size
    - Vertex inputs are bound by the pipeline layout order, so shaders may declare attributes in any order (the native rope particle shader does)
    - Shaders that write their fragment inputs (for example `v_TexCoord.xz *= v_reciprocalAspect;`) work: a written input becomes a global copy seeded from the input at the start of `main`
  - Missing
    - Full vertex attribute support (2D `a_Position` / `a_TexCoord` and the particle layout only)
    - Some GLSL constructs the rewrites do not cover
- [ ] Per-layer lighting and reflections in effects (see [Lighting and 3D](#lighting-and-3d))

## Bloom and HDR

- [-] Bloom
  - Works
    - LDR chain: quarter-resolution extract, blur and combine, with strength and threshold
    - Multi-level HDR chain with 1-8 iterations, scatter, strength, threshold and feather
    - The `general.hdr` flag, ambient, skylight and clear colors
  - Missing
    - Bloom tint is fixed to white
    - "Ultra HDR" output

## Anti-aliasing

- [x] Edge smoothing for scene wallpapers (`--antialias`, default `off`)
  - Works
    - MSAA 2x, 4x and 8x (`msaa2`, `msaa4`, `msaa8`), the same choices as Wallpaper Engine's Anti-aliasing option (None, MSAA x2, x4, x8)
    - FXAA 3.11 and SMAA 1x as post filters (`fxaa`, `smaa`), which Wallpaper Engine does not offer
    - MSAA falls back to 1 sample when the GPU cannot multisample the scene formats
  - Missing
    - Video and web wallpapers are not smoothed
    - Not yet compared pixel for pixel with Wallpaper Engine output

## Particles

- [-] Particle systems
  - Works
    - Emitters: sphere random, box random, point (default); multiple emitters per system
    - Initializers: lifetime, size, velocity, color, alpha, rotation, angular velocity, turbulent velocity; bounds a file omits take Wallpaper Engine's defaults (for example alpha 0.05..1, size 0..20, velocity -32..32) and an `exponent` skews the random draw
    - Emitter defaults when keys are omitted: rate 5 per second, distance 256
    - Operators: movement (gravity and drag), alpha fade (fade-in completes at `fadeintime`, fade-out starts at `fadeouttime`, both default 0.5), size, alpha and color change, angular movement, control-point attract/repel (local-space systems), alpha/size/position oscillation, turbulence
    - Renderers: sprite, sprite trail, trail (beam aspect ratio, camera-depth trails), connected rope and per-particle rope trails using the native rope shader
    - Blend modes: translucent and additive
    - Sprite sheets (grids and TEXS frame data) with sequence, random-frame and once modes, and frame blending through the `SPRITESHEETBLEND` combo
    - Refraction through the `REFRACT` combo with a normal map, reading the scene color
    - Child systems: `static`, `eventfollow`, `eventspawn`, `eventdeath` with origin, scale, `maxcount` and probability. Event children get one instance per parent particle with its own particle capacity; follow instances track the parent and are cleared when it ends; `instantaneous` emitters burst on creation and again whenever their instance is empty
    - Worldspace systems (particle flag bit 1): spawn position and velocity take the layer's origin, rotation and scale once, then simulate in scene coordinates, so gravity and drag are unscaled and sizes are not multiplied by the layer scale
    - Maximum particle count, start-time warm-up, perspective particles
    - Instance overrides: alpha, rate (time scale), size, count (emission scale), speed, lifetime, color, plus the per-override disable flags
    - Mouse-following control points, configured offsets and emitter control-point selection
    - Direct particle-layer `play`, `pause`, `stop` and `isPlaying` commands
    - Rope trails sample their history once per system and blend between samples in the shader, so trails move smoothly
    - A hidden particle layer (its own visibility or a hidden parent) freezes: state is kept and it resumes without catching up; visibility scripts keep running
  - Missing
    - Other emitters, initializers and operators (anything not listed above is ignored), for example vortex and maintain-distance
    - Child `angles` (the child's own rotation), the movement operator's separate worldspace option
    - Rope subdivisions and UV scrolling/smoothing
    - Audio-responsive particles
    - Material lighting
    - Script control of particle systems (control points)

## Animations

- [-] Property animations
  - Works
    - Keyframed `alpha` on image layers and keyframed effect constants, in single, loop and mirror modes with linear interpolation
    - Camera-path zoom and origin curves
  - Missing
    - Keyframed origin, scale, angles and color on objects
    - Bézier interpolation (keyframes are interpolated linearly)
    - `startpaused`, playback rate, named animations and animation events
    - Timeline control from scripts

## Puppet warp

- [-] Puppet warp
  - Works
    - `.mdl` (`MDLV`) parsing with the four known vertex layouts, with or without skinning
    - Skeleton, four bone weights per vertex, linear blend skinning
    - Animation clips (single, mirror and loop modes), multiple animation layers with rate, blend, additive and visibility
    - Attachment points that child layers follow
    - Effects on puppet layers run on the source texture before the mesh is assembled
  - Missing
    - Blend shapes (morph targets), bone constraints, inverse kinematics, spring and rigid simulation, interactive bones
    - Character sheets and texture channels
    - Script control of blend shapes

## Lighting and 3D

- [ ] 2D lighting, normal maps, light sources (point, spot, directional)
  - Ambient and skylight colors are passed to shaders only; nothing computes lighting
- [-] 3D model objects (scene `model` objects that point at a `.mdl` file)
  - Works
    - Static (unskinned) `.mdl` meshes, drawn with depth in the scene's perspective camera
    - Each submesh uses its own material, with its textures, blend mode, cull mode and depth settings
    - Scene camera (`eye`, `center`, `up`, `fov`, `nearz`, `farz`) and camera paths move the 3D view
    - `reflected` models are drawn in a floor mirror, and a material that samples `_rt_Reflection` shows that mirror
  - Missing
    - Skinned `.mdl` models, morph targets and physics bones (the `.mdl` parser reads neither)
    - Engine-computed lighting, shadows, volumetric lighting and fog
    - FBX/OBJ and other 3D model formats, PBR material maps, skeletal 3D animation
- [ ] Built-in 3D shaders (fur, vegetation, chroma)

## User properties

- [-] User properties
  - Works
    - Resolution of every `project.json` property by type (bool, slider, combo, color in 0..1 or 0..255, text)
    - Overrides from the desktop GUI's saved values and from repeatable `--set-property key=value`
    - Scene user bindings and conditional visibility resolve before parsing, including script-property overrides
    - Image properties (`scenetexture`): a picked image replaces the scene texture of its `usertextures` slot and the material's first texture
    - Preset values from a dependency project apply over the base defaults, then saved GUI values and `--set-property`
    - Initial `engine.userProperties` and `applyUserProperties` delivery after script initialization
    - Live changes from a second launch with the same wallpaper and `--set-property` update the running scene in place for: script property values (existing scripts keep running and read the new values in `update`), camera zoom (lens size), general settings (camera shake, bloom strength and threshold, ambient and skylight color, zoom), node origin and angles, effect constant values, particle overrides, sound volume and mute, and text alpha, text and color. Visibility, bloom on or off, clear color on or off, script source and animation changes, combos, textures and added or removed settings still reload the scene with every current value
  - Missing
    - Editor display conditions and groups
    - Material constants bound to a user property (`"user"` in material JSON) are not applied; only scene.json bindings are
    - User shortcut and file properties

## Audio

- [x] Audio playback (WAV, MP3, FLAC through miniaudio; Ogg Vorbis is decoded with stb_vorbis into memory when the sound loads), loop playback
- [x] Sound layers (see [Scene layers](#scene-layers)) and video audio
- [x] Silent mode: `--no-audio`, `-s`/`--silent` or `--mute` mute the output only; the visualizer keeps running. Diagnostic runs are always fully silent
- [x] Master volume: `--volume <n>` (0-100) at launch, and live volume/mute carried by a control-socket wallpaper switch
- [-] System audio capture and spectrum
  - Works
    - Captures the monitor of the chosen output (default: system output) at 48 kHz stereo
    - Smoothed 16, 32 and 64-band spectra per channel
    - Band levels average the last 50 ms, rise over about 30 ms and fall over 0.14 s
    - Spectrum uniforms for shaders and `engine.registerAudioBuffers` for scripts
    - Output device and spectrum on/off can change on a running wallpaper (`--audio-device`, `--no-audio-processing`)
    - Falls back to the system output while the chosen output is missing, and returns to it when it is back
  - Missing
    - Zeros when no monitor device exists
    - No volume control UI
- [-] Audio-responsive content
  - Works
    - Shader effects that read the spectrum uniforms (subject to the shader compiling)
    - Scripts that read the audio buffers
  - Missing
    - Other emitters and operators (anything not listed above is ignored)
    - Rope subdivisions and UV scrolling/smoothing
    - Audio-responsive particles

## Media integration

- [-] Media session (MPRIS)
  - Works
    - A source module (`src/shared/media/`) reads track title, artist, album, playback state and timeline from MPRIS players over sd-bus, and decodes album art from `file://` URLs
    - Track and playback changes are received through `PropertiesChanged` signals, including from players behind a D-Bus proxy (such as sandboxed browsers) whose signals carry a unique bus name
    - Median-cut color extraction (primary, secondary, tertiary, text, high-contrast)
    - Built only when libsystemd is available (`mpris` option); otherwise it is a no-op
    - Events reach scripts (`media*Changed`), and materials can sample `$mediaThumbnail` and `$mediaPreviousThumbnail` as 256x256 textures; artwork changes retain the preceding image for transitions
  - Missing
    - `http(s)` album art URLs

## SceneScript

Reference: [SceneScript documentation](https://docs.wallpaperengine.io/en/scene/scenescript/reference.html). Scripts run on one shared QuickJS runtime as ES modules, using the install's own `baseclasses.js` and `jsmodules`. `utils/script_corpus.cpp` loads every script of a Workshop folder and reports what fails.

- [x] Script runtime
  - Shared runtime, per-script module scope, `import ... from 'WEMath' | 'WEColor' | 'WEVector'`
  - 64 MB memory limit, per-call time budgets, and a script is disabled after three consecutive errors
  - `scriptproperties` overrides applied the way the real engine does
  - `--script-profile` logs the five scripts that spent the most time every 10 seconds
  - Scripts are scoped per scene: each wallpaper has its own `shared`, `localStorage` and layer ids, and events only reach the scripts of the active scene (needed while two wallpapers are alive in a transition)
- [-] Properties that can host a script
  - Works
    - `origin`, `scale`, `angles`, `visible`, `color` and image `size` of a scene object: `init(value)` runs once on the first frame (after the whole scene exists), then `update(value)` every frame with the property's current value; the result is written to the scene tree node or the layer. Values arrive as real `Vec2`/`Vec3` objects, and a number returned for a vector broadcasts to every component
    - Image `alpha` (`init(value)`, then `update(value)` every frame; a keyframed alpha is passed in as the value)
    - Text content (`init(string)` and per-frame `update(string)`)
    - `visible` of a group (an object without a layer) hides everything beneath it
    - Effect `visible` and effect constants (number, `Vec2`, `Vec3`); `thisObject` is the effect, and its `getAnimation()` controls the constant's keyframe animation (`startpaused`, `play()`, `rate`...)
    - Scene `general.zoom` scripts, including `applyUserProperties`
  - Missing
    - Other particle fields and camera properties
    - Scripts on text color, point size and other text properties
    - Four-component effect constants
- [-] Globals
  - [-] `engine`
    - Works: `frametime`, `runtime`, `timeOfDay`, `canvasSize`, `screenResolution`, `AUDIO_RESOLUTION_16/32/64`, `registerAudioBuffers`, `setTimeout`, `setInterval` (returning cancel functions), device/orientation queries
    - `userProperties` holds every project property (colors as `Vec3`), resolved from `project.json`, the GUI config and `--set-property`
    - Missing: `openUserShortcut` and `registerAsset` are stubs
  - [x] `console` (`log`, `info`, `debug`, `warn`, `error`; rate-limited)
  - [x] `shared`, `localStorage` (global and per-screen areas, 100 KB each, persisted per wallpaper under `~/.local/share/linux-wallpaperengine/localstorage/`)
  - [x] `Vec2`, `Vec3`, `Vec4`, `Mat3`, `Mat4`, `WEMath`, `WEColor`, `WEVector`, `MediaPlaybackEvent` (from the install)
  - [-] `thisLayer`
    - Works: `origin`, `scale`, `angles` (degrees), `parallaxDepth`, `visible` (read/write), `size` and `name` (read), `color`, `alpha`, `getParent()`, `getChildren()`, `getTransformMatrix()` (`Mat4`), `getAnimation`, `getAnimationLayer`, `getAnimationLayerCount`, `getTextureAnimation`
    - Works: text layers (`text`, `color`, `alpha`, `font`, `pointsize`, `padding`, `horizontalalign`, `verticalalign`, `limitwidth`, `maxwidth`, `limitrows`, `maxrows`, `opaquebackground`, `backgroundcolor`, `brightness`, `backgroundbrightness`; `anchor` is kept but the layout does not follow screen edges) and sound layers (`volume`, `play`, `stop`, `pause`, `isPlaying`)
    - Works: `solid` (the layer receives cursor events)
    - Works: `getEffect(name | index)` and `getEffectCount()`; an effect has `visible`, `name`, `getMaterialCount()`, `getMaterial(index)` (every shader constant of that pass is a property), `setMaterialProperty(name, value)`, `getMaterialProperty(name)` and `executeMaterialFunction(name)` (functions an effect defines to clear its buffers); a value set by a script replaces the constant's keyframes
    - Works: `transformAttachmentToTexture(layer, attachment)` (a `Mat3` into this layer's texture space)
    - Works: `setParent(parent, adjustTransforms?)` and `setParent(parent, attachment, adjustTransform?)` (with adjust, the layer stays where it is in the world), `rotateObjectSpace`, `getAttachmentIndex`, `getAttachmentMatrix`, `getAttachmentOrigin`, `getAttachmentAngles` (puppet attachments, world space)
    - Works: model layers (puppet): `createAnimationLayer`, `destroyAnimationLayer` (later layers shift down one index), `playSingleAnimation` (plays once and removes itself), `rootmotion` (off ignores the root bone's animated translation); `perspective` is kept but the 2D renderer ignores it
    - Not available for scripts on camera or scene-level properties (no owning layer)
  - [-] `thisObject`
    - Works: `visible`, `name`, `getAnimation()`; the effect itself for scripts on an effect property
  - [-] `thisScene`
    - Works: `getLayer(name | index)`, `getLayerCount()`, `enumerateLayers()`, `getLayerIndex()`
    - Works: `createLayer(config)` (an asset path, or an object shaped like a scene.json object: image, particle, text or sound; its own scripts and animations are bound), `destroyLayer`, `sortLayer`
    - Works: scene settings `bloom`, `bloomstrength`, `bloomthreshold`, `clearcolor`, `ambientcolor`, `skylightcolor`, `cameraparallax*` and `camerashake*` (read/write; bloom values apply live in HDR scenes only, other scenes bake them when the bloom passes are created)
    - Works: `getInitialLayerConfig(layer)` returns the object as authored in scene.json
    - Works: `getCameraTransforms()` and `setCameraTransforms({eye, center, up, zoom})`; `zoom` zooms the 2D view; `eye`, `center` and `up` drive the 3D model camera (the 2D view ignores them)
    - Works: `clearenabled`, `camerafade`, `fov`, `nearz`, `farz` (read/write; `fov`, `nearz` and `farz` apply to 3D model objects, the 2D view ignores them)
  - [x] `input`: `cursorWorldPosition`, `cursorScreenPosition` and `cursorLeftDown` follow the pointer
- [x] Animation handles: timeline, sprite-sheet and puppet animation layers (`rate`, `fps`, `frameCount`, `duration`, `frame`, `play`, `stop`, `pause`, `blend`, `visible`, `addEndedCallback`, `join`); `getAnimation` / `getTextureAnimation` return an object even when the layer has no such animation, so unguarded calls do not throw
- [-] Events
  - Works: `init`, `update`, `applyUserProperties` (once after the first init), `cursorEnter/Leave/Move/Down/Up/Click` on solid image layers, and `mediaStatusChanged`, `mediaPlaybackChanged`, `mediaPropertiesChanged`, `mediaThumbnailChanged`, `mediaTimelineChanged` from MPRIS
  - Works: `destroy` (when the scene is unloaded), `resizeScreen` (receives the new size as `x`, `y`) and `applyGeneralSettings` (once at start, with `language` taken from the locale)
- [x] Video texture handle (`thisLayer.getVideoTexture()`)
  - Works: `play()`, `pause()`, `stop()` (back to the first frame), `isPlaying()`, `duration`, `rate`, `loop` (off stops at the end), `getCurrentTime()`, `setCurrentTime(t)` (seeks the video and its audio track), `addEndedCallback()`
- [-] Particle handles (`thisLayer.getParticleSystem()`)
  - Works
    - System: `play()`, `pause()`, `stop()` (stops emission and clears the live particles), `isPlaying()`, `emitParticles(n)`
    - `instance`: `alpha`, `size`, `count`, `speed`, `lifetime`, `rate`, `colorn`
  - Missing
    - `instance.controlpoint0` to `controlpoint7` are stored, but nothing in the simulation reads them
    - Child systems are not separate instances
- [-] Bones, blend shapes and bone physics (`thisLayer`, puppet models)
  - Works
    - `getBoneCount`, `getBoneIndex`, `getBoneParentIndex`, `getBoneTransform` / `setBoneTransform` (world), `getLocalBoneTransform` / `setLocalBoneTransform`, `getLocalBoneOrigin` / `Angles` and their setters; a set replaces the animated pose of that bone
    - `getBlendShapeIndex`, `getBlendShapeWeight`, `setBlendShapeWeight`, `applyBonePhysicsImpulse` and `resetBonePhysicsSimulation` answer for a model without blend shapes or physics bones (index -1, weight 0, no effect), which is every model in the supported `.mdl` formats
  - Missing
    - Models with morph targets or physics bones: the `.mdl` parser reads neither
- [-] Model data (`IModelData`)
  - Works
    - `thisScene.createModelData({ shapes })`, `applyData`, `replaceData`, `destroyModelData`, the `IModelData.POSITION / NORMAL / UV / TANGENT_SIGNED / COLOR` constants, and `thisScene.createLayer({ model })`; asset handles from `engine.registerAsset()` work as materials and as `createLayer` arguments
    - The mesh is drawn flat into the layer's picture: each shape is textured with its material's first texture (white when it has none)
    - Confirmed on screen: a script-made triangle renders as a solid white shape of the expected size and position on the layer origin (deterministic `--capture` shot of a test scene)
  - Missing
    - Depth, lighting, normals, tangents, vertex colors and the material's own shader; `perspective`
    - Shapes with more than 65535 vertices

## Interaction

- [x] Mouse position and mouse-driven parallax
  - Works: `--pointer auto` (default) follows mouse motion from `/dev/input` anywhere on the desktop, on any compositor, when the user can read those devices (the `input` group or a udev rule). The tracked position starts at the centre, is clamped to the output, and can drift from the real cursor. The wallpaper surface reports the pointer only when no mouse device can be read (`--pointer surface` forces it)
  - Missing: no compositor-specific position source (Wayland has no global pointer API; InputCapture takes the pointer over at barriers, so it is not a passive read); touchpad-only laptops are not read by the evdev source
- [-] Pointer buttons
  - Works
    - Wayland layer-shell surfaces forward `wl_pointer` button and enter/leave events; the frame loop tracks the pressed-button mask and the cursor's scene-world position
    - A tested hit-test module finds the topmost visible solid layer under the cursor (rotation, non-uniform and negative scale, parents) and a tracker produces enter, leave, move, down, up and click
    - Solid image layers with cursor hooks are hit targets and their scripts receive the events
    - Layers with cursor hooks that are not solid get `cursorDown`, `cursorUp` and `cursorClick` for the primary button anywhere on screen, with the world position only (no hover, no local position)
    - A pressed layer retains move/up delivery outside its bounds, with current local coordinates for dragging
  - Missing
    - Live delivery to a background layer-shell surface has not been confirmed
- [ ] Interactive effects, particles and puppet bones

## Textures and asset formats

- [x] Asset names containing dots (such as a `.COM` fragment) still resolve their `.tex` file.

- [x] Wallpaper Engine `.tex`: RGBA8, RG8, R8, BC1/DXT1, BC2/DXT3, BC3/DXT5, LZ4-compressed payloads, multiple images and mip levels
- [x] Embedded PNG/JPEG payloads, GIF containers and MP4 video payloads inside `.tex`
- [-] Texture flags
  - Works: the no-interpolation flag switches image layers and their effect passes to nearest-neighbour sampling (pixel art stays sharp)
  - Works: effect targets of no-interpolation layers grow to their on-screen size, so repeated tiles stay even
  - Missing: the clamp flag from the header is not applied; effect passes still sample linearly
- [-] Materials, shaders and particle definitions
  - Works: loaded from wallpapers and from the install (see [wallpaper-engine-assets.md](wallpaper-engine-assets.md))
  - Missing: formats and fields not listed in the sections above
- [ ] Skinned `.mdl` models and other 3D model formats (FBX, OBJ)

## Platform, command line and tooling

- [x] Vulkan renderer (sokol) with GPU selection (`--list-gpus`, `--gpu`), frame cap (`-f`/`--fps`) and scaling (`--scaling default|fit|fill|stretch`)
- [x] Compatibility with upstream launcher flags: unsupported options (for example `--noautomute`, `--screen-span`) are recognized and value-parsed so they never become the wallpaper path, then logged as `ignoring unsupported option`
- [x] Info and listing flags: `-V`/`--version` (also names the build, `azpepoze`; the GUI reads it to recognize the engine), `--help-json` (every option as JSON for a settings page), `--list-outputs` (Wayland or X11 output names for `-r`), `--list-transitions`, `-l`/`--list-properties` (same layout as upstream, with `--set-property` and GUI-saved values applied)
- [x] Logging and config flags: `--log-level debug|info|warn|error`, `-q`/`--quiet`, and `--config <path>` to read a `config.json` from another place
- [x] `--disable-parallax` turns camera parallax off; `--disable-mouse` keeps the wallpaper from receiving mouse input or reading the global pointer
- [-] Wayland wlr-layer-shell backend (`-r`/`--screen-root`, `--layer`; with `--debug` also `--debug-layer-size`, `--debug-layer-anchor`)
  - Works: background, bottom, top and overlay layers, anchoring, output selection, pointer motion and buttons, parallax
  - Missing: `--scaling stretch` and `--clamp` are accepted but ignored
- [-] GNOME extension backend (`--backend gnome`, GNOME 48-51)
  - Works: a fullscreen window that the GNOME Shell extension clones into the background (see [GNOME](../desktops/gnome.md) and [Platforms](../desktops/platforms.md))
  - Missing: multi-monitor in one process; a real GNOME session is unverified in CI
- [x] Headless capture ([Capture](../usage/capture.md)): `--capture`, `--capture-every`, `--capture-dir` and the other `--capture-*` flags, and `--screenshot` for one file
  - Works: PNG shots at scene times, repeats by interval or every frame, `manifest.json` with the times of each shot, and a fixed step so the same wallpaper gives the same picture
  - Missing: video and web wallpapers may not move exactly with scene time
- [x] Debug options (`--debug`): `--debug-capture-dump` folder per shot (render graph, shaders, uniforms), `--debug-no-effects`, `--debug-no-particles`, `--debug-no-bloom`, `--debug-sandbox`, `--debug-no-ui`, and an ImGui inspector
- [x] Scene-tree search by name or ID: results show IDs and parent paths; selecting a result expands its ancestors, and clearing search preserves the selection. Automatic scrolling is limited to revealing search selections.
- [x] Debug selection bounds: image/text outlines follow rotated placement; selected groups show descendant outlines, combined bounds and world origin
- [x] Headless scene-data corpus checks: `bin/debug/scene_parser_tests --corpus <workshop-content-dir>` checks metadata, object retention, IDs, parent links, finite scales and numeric scale bindings through the production parser. These checks do not verify GPU output or unsupported scene features.
- [-] Desktop integration
  - Works
    - Wallpaper surface through wlr-layer-shell (see above), GPU enumeration and selection (also on the layer surface), frame cap
    - Package extraction CLI (`--extract-only`)
    - Debug sandbox, scene tree keyboard navigation, wallpaper path copy and a sound-layer mute toggle (cursor calls are skipped on layer surfaces)
  - Missing
    - Multi-monitor rendering from one process, per-monitor, spanned and cloned wallpapers (run one process per output)
    - Pause/resume and mute/unmute controls while running
    - Fullscreen-application detection and screensaver mode
    - A runtime control interface beyond the command line and the liquid-wallpaper switch socket
- [x] Unit tests in `tests/` (`xmake test`) and the script corpus runner in `utils/` (`xmake build script_corpus`)
- [x] CI runs formatting and static analysis (`xmake check`)

- [x] Diagnostic readback converts float/HDR and single/dual-channel targets to RGBA8 before PNG export.

## Performance settings

Wallpaper Engine's Performance tab, and what this project does for each item.

- [x] FPS
  - `-f`/`--fps` caps the frame rate
- [x] Anti-aliasing (see [Anti-aliasing](#anti-aliasing))
- [-] Texture resolution
  - Works: `--downscale` sets texture size
  - Missing: the High Quality, High Performance and Automatic presets
- [-] Post-processing
  - Works: effects and bloom run
  - Missing: a Disabled, Enabled or Ultra setting outside debug builds
- [-] Reflections
  - Works: model reflections render when a scene uses them
  - Missing: an on/off setting
- [ ] Shadows
  - Missing: Disabled, Low, Medium, High and Ultra
- [ ] Volumetric lighting
  - Missing: Disabled, Low, Medium, High and Ultra
- [ ] Quality presets (Low, Medium, High, Ultra)
- [x] Pause on suspend or minimize
  - Pauses when the app is suspended or iconified
- [ ] Other app maximized or fullscreen
  - Missing: the pause and keep-running choices; fullscreen flags are accepted and ignored
- [ ] Other app playing audio
- [ ] Display asleep
  - Missing: the stop and free memory choice
- [ ] Application rules

## General settings

Wallpaper Engine's General tab, and what this project does for each item.

- [ ] Recording threshold
- [ ] Reload when changing output device
- Not applicable: video framework (Scene DX11, HDR), Windows only
- [-] Video hardware acceleration
  - Works: hardware video decoding runs
  - Missing: an on/off setting
- [ ] Video loading (From disk, In-memory)
- [ ] Video loop (Default, Sync clock, Sync topology)
- Not applicable: WebM framework, since web wallpapers use Qt6 WebEngine
- [ ] Process priority
- [ ] Pause when VRAM is exhausted
- [ ] Hide other applications in mini mode
- [ ] Use high-precision timers
- [ ] Restart after crashing

## RGB hardware

- [ ] RGB hardware integration (Corsair iCUE, Razer Chroma), RGB source layers, web wallpaper RGB API
