# AI Disclosure 

AI coding tools **were** used to assist in the creation of this plugin!

# RetroLighting

Stylized retro lighting for Unreal Engine that bypasses the renderer's lighting entirely. All materials are **Unlit** — the plugin computes lighting itself, per pixel in the material: fully dynamic, shadowless, full-wrap (no N·L) distance-falloff lights, spotlights, anti-lights, Quake-style light animation, and a global ambient. The look is flat-shaded 90s software renderer; the mechanism is a modern forward loop. No engine lights, no Lumen, no shadow maps, no baking.

Two modules: `RetroLighting` (runtime) and `RetroLightingEditor` (material tools + editor preview).

## Quick start

1. Enable the plugin. If the material assets are missing or broken, run **Tools → Retro Lighting → Create/Repair Retro Material Assets** (they're generated from code).
2. Give your meshes retro materials (see below).
3. Place **Retro Light** actors (or add a `RetroLightComponent` to any actor). Add a **Retro Skylight** when the world needs ambient light. The world subsystem picks everything up automatically, in-editor and at runtime.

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
- **Anti-Light (Negative)** — darkens proportionally with the same falloff; use to kill leaks or carve dark corners.
- **Ambient Light** — adds a bigger, dimmer companion light for a two-band look (uses a second light slot).
- **Never Cull or Fade** *(advanced)* — keeps the light at full strength regardless of view distance and prioritizes it when the budget fills. Use extremely sparingly: it can displace visible lights, and the hard 64-entry limit still applies.

Budget: 64 simultaneous lights. Distant lights fade out and free their slots; when it still overflows, nearest lights win and the last slots rank-fade.

### Per-view lighting

Lights and views have **View Channels** (8-bit mask, advanced property; default = Main View). Ordinary cameras render only Main View lights. A **Retro Scene Capture 2D** component (drop-in `USceneCaptureComponent2D` replacement) renders whichever channels its own mask selects — before each capture it swaps that view's light set into the data channel, renders, and restores main-view data, so the special lights exist *only* in the capture's output. Its **Max Capture FPS** caps the capture rate (0 = every frame); the render target holds the last image between captures, which reads as cheap camcorder hardware and skips the capture's render cost on the frames between.

### Skylight

Place one **Retro Skylight** actor to provide uniform ambient light for the world. Its `Light Color × Intensity` overrides the project fallback and updates live in editor and at runtime. Disabling or removing it restores the fallback, which is fully black by default. If multiple enabled Retro Skylights exist, the first registered one wins and the subsystem logs a warning.

## Runtime diagnostics

Run `stat RetroLighting` in the console to display the subsystem's CPU timings and its live light-budget snapshot. The counters show registered and enabled lights, in-range candidates, lights removed by distance culling, lights dropped because the 64-entry budget is full, and the number of entries uploaded to the material parameter collection. Ambient companions consume and appear as a second uploaded entry.

In editor sessions with more than one supported world, counters describe the world processed most recently; timings use Unreal's normal stat aggregation.

## Settings

**Project Settings → Plugins → Retro Lighting**: `GlobalAmbient` (black by default; fallback used only when no enabled Retro Skylight exists), `LightCullDistance` / `LightFadeBand` (distance culling).

## Editor niceties

- **Tools → Retro Lighting → Retro Fullbright** — render everything at full brightness while editing dark areas (`RetroLighting.Fullbright` cvar).
- Switching the viewport to **Unlit** also shows retro materials fullbright (editor only).
- Lighting previews live in the editor; new/edited materials and lights are picked up automatically.

## License

Public domain ([The Unlicense](LICENSE)) — do whatever you want with it.
