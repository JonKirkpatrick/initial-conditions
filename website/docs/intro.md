# Initial Conditions Engine

Initial Conditions is a C++23 game and an engine in progress. It is a practical
exploration of what it takes to build a living 3D world: organizing game state,
streaming real terrain, simulating a changing sky, and rendering it all in
real time.

The project is intentionally grounded in a playable scene rather than a
standalone engine framework. Its current setting is a coastal camp near
St. John's, Newfoundland, built on real elevation data. That scene gives the
engine concrete problems to solve—from keeping terrain available as the camera
moves, to drawing an ocean, a day-and-night sky, shadows, and ambient
occlusion.

## What the project explores

- **A data-oriented entity system.** Entities and components are managed with
  Structure of Arrays storage, generational handles, and deferred changes.
  This provides a foundation for updating many game objects efficiently. Start
  with the [ECS architecture](./CoreModules/ECS.md).
- **Streaming terrain backed by real elevation data.** The terrain is divided
  into tiles. A background worker loads data as the player moves, while the
  main thread owns the cache and GPU updates. Learn how this works in
  [TerrainStreamer](./EnvironmentalSystems/TerrainStreamer.md) and
  [World Coordinates](./EnvironmentalSystems/WorldCoords.md).
- **A real-time rendering pipeline.** The current renderer uses OpenGL and
  GLSL shaders for terrain, the ocean, atmosphere, shadows, and screen-space
  ambient occlusion. The renderer is part of the working game today; Vulkan is
  a planned direction, not an implemented backend.
- **A sky that follows time and place.** Astronomy code calculates celestial
  positions and lighting from the configured date, time, and location. See the
  [Astro system](./EnvironmentalSystems/AstroNamespace.md).
- **The surrounding game systems.** The engine connects input actions and
  scene management with a HUD, ImGui tools, assets, and SFML audio. The
  [GameEngine overview](./CoreModules/GameEngine.md) describes the main loop
  and input flow.

## How to read these docs

The documentation mixes explanations of existing systems with design notes
about work that is still ahead. The **Core Modules** and
**Environmental Systems** pages describe current parts of the codebase. The
[renderer backend decision](./loose-documents/ADR-001-renderer-backend-boundary.md)
and [Vulkan migration roadmap](./loose-documents/Renderer_Vulkan_Migration_Roadmap.md)
describe intended future work; they should not be read as evidence that the
migration is complete. For generated class, namespace, and source-file
details, browse the [C++ API reference](./api/index_classes.md).

## Current scope

This is a work in progress, not a finished or general-purpose game engine.
The project is evolving through its needs: a small open-world experience first,
with the underlying systems made understandable and documented as they grow.
The current renderer is OpenGL, and the coastal camp is the main playable
setting. The docs aim to make both the implementation and the longer-term
design direction easier to explore.
