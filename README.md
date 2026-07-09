# AI Disclosure 

AI coding tools **were** used to assist in the creation of this plugin!

# RetroLighting

Stylized retro lighting for Unreal Engine that bypasses the renderer's lighting entirely. All materials are **Unlit** — the plugin computes lighting itself, per pixel in the material: fully dynamic, shadowless, full-wrap (no N·L) distance-falloff lights, spotlights, anti-lights, Quake-style light animation, and a global ambient. The look is flat-shaded 90s software renderer; the mechanism is a modern forward loop. No engine lights, no Lumen, no shadow maps, no baking.

Two modules: `RetroLighting` (runtime) and `RetroLightingEditor` (material tools + editor preview).

## Quick start

1. Enable the plugin. If the material assets are missing or broken, run **Tools → Retro Lighting → Create/Repair Retro Material Assets** (they're generated from code).
2. Give your meshes retro materials (see below).
3. Place **Retro Light** actors (or add a `RetroLightComponent` to any actor). That's it — the world subsystem picks everything up automatically, in-editor and at runtime.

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

Budget: 64 simultaneous lights. Distant lights fade out and free their slots; when it still overflows, nearest lights win and the last slots rank-fade.

## Settings

**Project Settings → Plugins → Retro Lighting**: `GlobalAmbient` (flat ambient added everywhere, live-tunable), `LightCullDistance` / `LightFadeBand` (distance culling).

## Editor niceties

- **Tools → Retro Lighting → Retro Fullbright** — render everything at full brightness while editing dark areas (`RetroLighting.Fullbright` cvar).
- Switching the viewport to **Unlit** also shows retro materials fullbright (editor only).
- Lighting previews live in the editor; new/edited materials and lights are picked up automatically.

## License

Public domain ([The Unlicense](LICENSE)) — do whatever you want with it.
