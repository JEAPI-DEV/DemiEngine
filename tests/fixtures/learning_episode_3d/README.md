# Three-dimensional state episode probe

The existing native episode boundary advances one Jolt dynamic sphere with
gravity disabled. A three-component Box action sets its velocity; observations
read the live 3D position and velocity as JSON arrays. Lua does not integrate
position or implement a second simulation.

`demi-episode-environment-tests` verifies movement on x/y/z, axis-specific
reversal, action validation and deterministic reset/replay through this fixture.
It uses state observations only and does not qualify Camera3D image capture.
