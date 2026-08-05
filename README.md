# AI Disclosure 

AI coding tools **were** used to assist in the creation of this plugin!

# RetroLighting

Stylized retro lighting for Unreal Engine that bypasses the renderer's lighting entirely. All materials are **Unlit** — the plugin computes lighting itself, per pixel in the material: fully dynamic, shadowless, full-wrap (no N·L) distance-falloff lights, spotlights, anti-lights, Quake-style light animation, and a global ambient. The look is flat-shaded 90s software renderer; the mechanism is a modern forward loop. No engine lights, no Lumen, no shadow maps, no baking.

Two modules: `RetroLighting` (runtime) and `RetroLightingEditor` (material tools + editor preview).

## Quick start

1. Enable the plugin. If the material assets are missing or broken, run **Tools → Retro Lighting → Create/Repair Retro Material Assets** (they're generated from code).
2. Give your meshes retro materials (see below).
3. Place **Retro Light** actors (or add a `RetroLightComponent` to any actor). Add a **Retro Skylight** when the world needs ambient light, and a **Retro Environment** for the plugin's sky and fog. The world subsystem picks everything up automatically, in-editor and at runtime.

## Materials

Anything using a material rooted at `M_RetroWorld` is lit by the plugin. Three ways to get there:

- **From textures:** select textures in the Content Browser → right-click → **Create Retro Material(s)**. Makes one `M_RetroWorld` instance per texture.
- **Convert existing instances:** select material instances → right-click → **Convert to Retro Material(s)**. Reparents them onto `M_RetroWorld` in place, carrying over a texture parameter (default `BaseColorTexture`) as the Albedo — everything referencing them becomes retro.
- **Custom materials:** build your own Unlit material and drop in the **MF_RetroWorldLighting** material function (category "Retro Lighting") to get the lighting term.

## Lights

`RetroLightComponent` properties:

- **Color / Intensity / Radius** — the basics. Falloff is pure distance, no normal term, zero at Radius.
- **Falloff Mode** — `Windowed` (classic compact pool) or `InverseSquare` (hot core + room-filling tail). **Falloff Exponent** tunes the curve.
- **Vertical Falloff** — squash the light vertically (>1 for ceiling lamps that shouldn't climb walls, 0 for a cylinder).
- **Spotlight** — cone mode aimed down the component's +X axis, with inner/outer angles.
- **Light Style** — Quake-style animation string (`a`..`z` = brightness 0..~2, one char per 0.1s, looping). E.g. flicker, pulse.
- **Audio Component** — pick an audio component on the same actor and its volume follows the light: silent while off, scaled by the Light Style brightness while on (same clock as the renderer, so a flickering light gets a matching flickering hum). **Audio Volume Scale** multiplies on top.
- **Anti-Light (Negative)** — darkens proportionally with the same falloff; use to kill leaks or carve dark corners.
- **Ambient Light** — adds a bigger, dimmer wash around the light for a two-band look (spotlights: centered where the beam lands). Computed inside the light's own budget slot.
- **Never Cull or Fade** *(advanced)* — keeps the light at full strength regardless of view distance and prioritizes it when the budget fills. Use extremely sparingly: it can displace visible lights, and the hard 64-entry limit still applies.

Budget: 64 simultaneous lights. Distant lights fade out and free their slots; when it still overflows, slots go to the lights estimated brightest at the view (base intensity × color luminance over squared distance — flicker styles don't churn the ranking). Lights already holding a slot get a small score bonus so near-ties don't flip-flop, and slot wins/losses crossfade over `LightTransitionTime` (a few slots are held in reserve so evicted lights can fade out even at full budget) — churn dims smoothly instead of popping.

### Per-view lighting

Lights and views have **View Channels** (8-bit mask, advanced property; default = Main View). Ordinary cameras render only Main View lights. A **Retro Scene Capture 2D** component (drop-in `USceneCaptureComponent2D` replacement) renders whichever channels its own mask selects — before each capture it swaps that view's light set into the data channel, renders, and restores main-view data, so the special lights exist *only* in the capture's output. Its **Max Capture FPS** caps the capture rate (0 = every frame); the render target holds the last image between captures, which reads as cheap camcorder hardware and skips the capture's render cost on the frames between.

### Skylight

Place one **Retro Skylight** actor to provide uniform ambient light for the world. Its `Light Color × Intensity` overrides the project fallback and updates live in editor and at runtime. Disabling or removing it restores the fallback, which is fully black by default. If multiple enabled Retro Skylights exist, the first registered one wins and the subsystem logs a warning.

### Environment: sky and fog

Place one **Retro Environment** actor to add a sky and cheap analytic fog without an engine fog actor, Post Process Volume, or post-process material. It runs as one full-resolution shader pass before depth of field, bloom, and tonemapping. If multiple enabled environments exist, the first registered one wins and the subsystem logs a warning.

Sky modes:

- **Procedural** blends `Horizon Color` into `Zenith Color`.
- **Cubemap** samples a `TextureCube`.
- **Equirectangular** samples a 2:1 panorama texture.
- Actor rotation orients the sky. Texture skies can use bilinear or nearest filtering.

Fog modes are **Linear**, **Exponential**, and **Exponential Squared**. `Start Distance` leaves a clear area around the camera; exponential density 1 reaches roughly 63% at 10,000 cm. Optional height fog analytically integrates an exponential layer instead of ray marching: the actor's Z is the base height and `Height Falloff` is measured per 1,000 cm. `Sky Fog Amount` and `Sky Fog Horizon Falloff` tint only the horizon rather than treating the infinitely distant sky like geometry.

Environment settings and transforms update live in editor and at runtime. With no enabled Retro Environment, no environment draw pass is submitted.

`Retro Scene Capture 2D` defaults to **Final Color HDR**, so it receives the world environment. Other Final Color sources also work. Scene Color, depth, normal, and base-color capture sources are copied before post processing and therefore omit sky/fog; the component logs this once while preserving the selected diagnostic source.

V1 targets desktop SM5+ rendering. Fog is reconstructed from opaque scene depth, so opaque/masked geometry is correct, but translucent pixels can inherit the depth of geometry behind them and After-DOF translucency is not fogged. Local volumes, volumetric shafts, scattering, animated skies, face atlases, fog bands/dither, environment blending, and per-capture overrides are outside v1.

## Runtime diagnostics

Run `stat RetroLighting` in the console to display the subsystem's CPU timings and its live light-budget snapshot. The counters show registered and enabled lights, in-range candidates, lights removed by distance culling, lights dropped because the 64-entry budget is full, and the number of entries uploaded to the material parameter collection. Every light — ambient washes included — uses exactly one entry.

In editor sessions with more than one supported world, counters describe the world processed most recently; timings use Unreal's normal stat aggregation.

## Experimental

`RetroLighting.VertexLighting 1` evaluates the light loop per vertex (Gouraud) instead of per pixel — much cheaper on dense scenes and closer to Quake/PSX-era shading, at the cost of banding across large polygons and tight spotlights slipping between vertices. It's a live toggle (the generated material carries both paths and a flag selects one), so compare looks with a single console command. Requires re-running **Tools > Retro Lighting > Create/Repair Retro Material Assets** once after updating to a plugin version that includes it.

`RetroLighting.DiffuseMode` adds a normal-facing term to the per-light falloff: `0` (default) keeps the original position-only look, `1` is half lambert (`(N·L * 0.5 + 0.5)²` — shaded but never fully dark), `2` is plain lambert for comparison. It uses the vertex normal (unlit materials never evaluate a normal map), and ambient companion entries and anti-lights stay omnidirectional so room washes and darkening are unaffected. Change it live in the console; no recompile or reimport needed.

## Settings

**Project Settings → Plugins → Retro Lighting**: `GlobalAmbient` (black by default; fallback used only when no enabled Retro Skylight exists), `LightCullDistance` / `LightFadeBand` (distance culling), `LightTransitionTime` (slot win/loss crossfade; 0 = instant).

## Editor niceties

- **Tools → Retro Lighting → Retro Fullbright** — render everything at full brightness while editing dark areas (`RetroLighting.Fullbright` cvar).
- Switching the viewport to **Unlit** also shows retro materials fullbright (editor only).
- Lighting previews live in the editor; new/edited materials and lights are picked up automatically.

## License

Public domain ([The Unlicense](LICENSE)) — do whatever you want with it.
