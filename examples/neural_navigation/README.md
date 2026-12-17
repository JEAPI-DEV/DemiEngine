# Visual neural navigation

Run this project in the native editor or CLI. WASD moves the blue body through
real Box2D walls towards the green goal. R resets the arena. P loads the locally
trained policy after installation; `demi learn` runs engine-owned training. The policy
uses the real camera image and velocity, submits asynchronous native inference,
and retains its last physical action while a capture/inference request is
pending. Asynchronous wall-clock runtime behavior is not identical to the
trainer's paused six-tick decisions; qualify it separately before claiming
runtime success. Requests are cancelled on reset/destruction.

The engine discovers the game-owned task at `scripts/learning.lua`. Its
`describe()` returns the observation/action spaces and the learning configuration
from `scripts/navigation/learning.lua`: three explicit convolution layers,
spatial flattening, velocity fusion, actor/value heads, optimizer, supervised
warmup and MaskablePPO refinement. Change that Lua source to design a different model;
the Python backend only executes the generic graph and training algorithms.

After installing the [learning tools](../../tools/learning/README.md):

```sh
demi learn train --project examples/neural_navigation --steps 20000
demi learn evaluate --project examples/neural_navigation --episodes 20
demi learn export --project examples/neural_navigation --install
```

Maps now vary: `scripts/navigation/layouts.lua` owns an 8x8 grid with four to
ten blocked cells. A fixed pool of 128 training layouts, 32 validation layouts and 32 fresh test
layouts are deduplicated using canonical occupied-cell signatures. The first
validation pool informed model recovery, so it is not a final held-out test.
Reset seeds choose both the layout and free start/goal cells throughout the
map. The native navigation grid's four-neighbor A* rejects disconnected or
trivial endpoint pairs. The clear outer ring gives a bounded fallback route;
`info.layout_fallback` reports its use. R chooses a fresh episode seed.

Training enables `environment.context.detour_curriculum`: half of reset seeds
request nearby endpoints (Manhattan distance at most four cells) whose native
A* route requires at least four extra edges. The request parity flips after
each full pool traversal. The seed's selected geometry remains fixed; layouts
without a qualifying pair keep their ordinary endpoints and report
`info.pair_mode = "detour_unavailable"`. Other modes are `ordinary` and
`detour`. Evaluation explicitly disables the curriculum and retains its original
endpoint distribution. Over training seeds 8203..10000, qualifying local detours
increased from 12/1798 (0.67%) to 645/1798 (35.87%). A numerical native teacher
probe reached 128/128 goals, including 45 detours, with all 2845 actions allowed
by the masks. This establishes feasible supervision, not learned success; see
the [qualification record](../../docs/neural-learning-integration.md).

Warmup labels follow native A* waypoints with clearance for the Box2D player.
Teacher actions are training-only `info` metadata, additionally disabled by
`supervision = false`; visual features remain the rendered 64×64 RGB image and
two velocity values. Masked action selection additionally consumes five local
collision-validity booleans, without goal or path information. Layout identity, seed and path length are audit metadata,
never policy inputs. Reward measures remaining route progress rather than
encouraging the player to push against a wall. Final evaluation selects
`map_pool = "test"` (training iteration uses `validation`) with supervision disabled while retaining the same goal
radius and 160-decision episode limit. A different seed alone is not evidence
of unseen geometry: compare the actual `layout_id` values.

The previous fixed-map policy reached **37/40** evaluation goals and **5/5**
live goals. Those are historical results, not procedural-map qualification.
The subsequent unmasked procedural recovery policy reached **89/128** test
starts; it still failed some wall contacts. Masked-policy results are recorded
separately in [the qualification record](../../docs/neural-learning-integration.md).
This is one navigation task and integration probe, not a complete autonomous NPC system.

## Native end-to-end qualification

After exporting and installing a policy, run
`demi test linux --project examples/neural_navigation` to check actual camera
readback and repeated model actions through Lua. This uses the engine test
framework, without desktop input injection. Its geometry audit checks every
training/validation/test layout for identity disjointness, deterministic regeneration,
free A* routes and interior starts. The policy check intentionally fails
if the optional trained model has not been installed.


The physical E2E suite also drives the player into an enabled procedural wall
for 0.8 seconds and requires contact without crossing the collider. Its final
live-policy check uses five fresh test-pool seeds and still requires at least
four successful goals. Validation results and previous fixed-map results are
kept as historical evidence; they do not replace that final test.

## Training feedback

The Lua task computes feedback from the body pose after each real Box2D step.
`navigation/feedback.lua` settles each fixed tick once; reading observations
again cannot repeat penalties or the success bonus. The source-owned
`learning.feedback` weights reward only improvements beyond the episode's
best remaining route distance, charge time, penalize requested motion blocked
by collision, and penalize 30 ticks without a new best. Progress must exceed
`progress_epsilon`; smaller changes accumulate against the previous best until
they cross that threshold. Moving away and revisiting previously reached ground
do not reset the stall clock or repeat progress credit. `away_ticks` still
records actual movement away, without a separate moving-away reward term.
Reaching the original 0.6-unit goal radius awards 10 once.

This intentionally changes the task reward from signed per-tick distance
differences. The previous rule let back-and-forth motion repeatedly reset
stalling, including on the away leg. The new episode-best ledger prevents that
cycle; it is not a claim of discount-consistent potential-based shaping. Existing
weights are unchanged by editing this rule, and improved learned behavior still
requires new training and independent live qualification.
`scripts/tests/feedback_cases.lua` checks repeated movement cycles, genuine
new progress, sustained retreat, tiny jitter and once-only goal bookkeeping.

`info.feedback` exposes flat numeric `tick_*` components and cumulative
`episode_*` components for progress, time, blocked motion, stalling and goals,
plus counters. The tick components sum to the Lua observation reward. The
change in cumulative episode components across a six-tick native Gym step sums
to that step's returned scalar reward. At the 160-decision timeout,
`info.failure_reason` distinguishes blocked/stalled timeouts from other
failures. These diagnostics and teacher labels remain outside policy inputs.
They explain the task's feedback; they do not supply a language critique to the
policy. Reward changes require new training/qualification and make historical
return values incomparable without accounting for the changed weights/timing.

## Local collision action masks

`Task.action_masks()` and `info.action_mask` expose five booleans in
stop/right/up/left/down order. Stop is always valid. The other entries query the
player's authored box, current scale and prospective six-tick movement endpoint
against actual enabled colliders, excluding the player. This example's
axis-aligned walls/player are wider than a decision step, so the endpoint cannot
skip a wall. Masks request the native box query's exact-overlap mode
(`distance_tolerance = 0`) and use a 0.015 contact margin so a resting wall
contact still permits parallel escape. Other ground-probe callers retain the
native query's default 0.06-unit separation tolerance. This is local collision
filtering, with no goal, navigation grid or teacher path input.

New masked exports take a boolean `action_mask` tensor shaped `[batch, 5]`.
The runtime supplies that input and rechecks the latest physical mask before
choosing an action from asynchronously returned logits. An export without that input fails with an explicit instruction to export/install
the current masked model; the example has no legacy-policy fallback. The exact reported wall arrangement
`grid8:11.12.14.18.25.26.44.51` is a separate source-owned E2E regression,
not inserted into any training pool. Its learned-policy case requires a masked
model and eventual goal completion, without a path fallback or random escape.
