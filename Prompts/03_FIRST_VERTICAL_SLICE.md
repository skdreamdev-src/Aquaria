Implement the first AQUARIA vertical slice according to `Docs/ROADMAP_AND_ACCEPTANCE.md`.

Scope strictly limited to:
- one aquarium tank and boundaries,
- camera orbit/pan/zoom,
- three placeholder fish species with basic bounded swimming,
- feeding interaction,
- basic water state,
- one compact functional filter with mechanical and biological behavior,
- compact water/filtration UI,
- versioned save/load for tank, fish, and filter.

Read `Docs/FILTRATION_SYSTEM_SPEC.md` carefully. Keep simulation independent from render frame rate. Add tests for nitrification direction, flow reduction from clogging, mechanical solids capture, and save/load. Do not add visitors, multiplayer, large filtration facilities, or unrelated features. Work incrementally and report build/test results honestly.
