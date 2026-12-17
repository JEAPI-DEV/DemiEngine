# Neural learning integration

Status: experimental foundation and project-owned neural authoring qualified on
Linux/NVIDIA. The small navigation task now has measured goal completion;
general RPG NPC behavior remains future work.
Maintained public contract: [neural models and learning](https://demiengine.de/docs/neural-models)
(`tools/package-store/templates/docs/content/neural-models.html.twig`).

## Ownership

- ONNX Runtime owns graph execution, kernels, tensor allocation and provider
  scheduling. `runtime/neural` exposes immutable tensors and named model I/O,
  without ORT types in public headers. CPU/GPU provider selection is model-load
  work, not per-frame work. The optional private CUDA copy adapter exists because
  ORT 1.23's legacy CUDA provider does not implement the environment-level
  `CopyTensors` transfer registry; it calls runtime copy APIs, never custom kernels.
- `assets/NeuralModelAsset` validates manifests and embedded model sources.
  Existing asset workers prepare sessions; the inference service publishes them.
  Import inspection explicitly uses CPU; this is not GPU qualification.
- `NeuralService` owns bounded asynchronous execution, per-run cancellation and
  epoch invalidation. Immutable model handles retain resources across asset
  unload; no results apply directly to the world. Explicit state tensors belong
  to the NPC caller rather than hidden mutable model state.
- `render/CameraObservation2D` captures the actual world via existing renderer
  resources. Runtime capture borrows the live graphics host. Training's
  `CameraObservationHost2D` owns an offscreen Vulkan host. Readback buffers retain
  lifetime across GPU latency and distinguish completion from cancellation.
- `learning/EpisodeEnvironment` reuses `EmbeddedRuntimeSession`; task rules and
  rewards stay in Lua. Python adapts typed values into Gymnasium and delegates
  optimization to PyTorch/SB3. There is no parallel Python simulation.
- Linux packaging stages explicitly supplied runtime distributions and notices,
  with a library allowlist, containment checks and hash records. It does not
  copy Python environments or GPU drivers into games.

## Scope and limits

The user's Living Neural NPC blueprint is the upper-bound research direction,
not a hardcoded architecture. Named inputs/outputs permit separate visual,
proprioceptive, recurrent and token branches, and caller-owned models can run
at separate rates. The experiments now cover visual navigation, recurrent policy
memory and world-model prediction. Tactical planning, external memory,
cooperation, language grounding and long-running curricula remain future work.

Images currently travel GPU render -> CPU RGB staging -> inference input.
This is not zero-copy Vulkan/compute interoperability. Image layout conversion,
casting and normalization belong inside the exported example graph. Opaque
recurrent outputs can remain device resident when the provider supports it.

Dense float32/int64/uint8/bool I/O and embedded weights are supported. The 64 MiB
source/tensor checks bound engine-owned buffers, not backend activation memory.
Alternate providers and Android are not qualified merely because the SDK
exposes an API. GPU memory/performance and packaged runtime relocation require
actual hardware tests. Numeric headless tests cannot validate image observations.

## Initial foundation qualification

2026-11-06, optimized `linux-release`, RTX 3070 Ti Laptop GPU (8 GiB),
ONNX Runtime 1.23.2, PyTorch 2.9.1+cu128:

- Native inference reports `cuda`, resident tensors enabled, no CPU fallback.
  Typed/scalar inputs, independent recurrent states, cross-model alias ownership,
  cancellation, bounded admission, stale epochs and asset publication pass.
  Impossible-device tests verify a single detailed warning at load, unchanged
  provider selection across submissions and strict-mode rejection.
- Real offscreen Vulkan capture passes color/orientation, readback ownership,
  context retirement, busy handling, animation timing and reset checks. Numerical
  headless capture rejects explicitly rather than returning fake pixels.
- Episode, Lua camera, Lua neural, Python Gym bridge, asset import/reimport and
  packaging tests pass. Existing asset-service, asset-pipeline, Lua reload,
  Lua scripting and stub-contract regression suites pass too.
  Final optimized editor, CLI, standalone runtime and Python bridge builds pass;
  the server build also passes. The final focused run has 14 passing suites.
- Full-size windowed E2E passes owned RGB capture and repeated exported-policy
  inference. Requested window size: 3840x2100; SDL/compositor scaling determines
  the actual drawable. Logs confirm Vulkan rendering and CUDA inference.
  No desktop input injection was used.
- A relocated player launcher runs without developer `LD_LIBRARY_PATH`. Native
  inference under its bundled libraries passes the GPU gate. `LD_DEBUG=libs`
  confirms ORT, CUDA runtime, cuDNN, cuBLAS, cuFFT and cuRAND load from the bundle.
  This is same-machine relocation, not clean-install distribution qualification.

Logs: `build/linux-release/neural-*.log`; live E2E evidence:
`examples/neural_navigation/build/linux/qualification/`. These are focused gates,
not a claim that the entire repository test suite ran.

Tests exposed and fixed two integration defects: returned CUDA tensors must
retain their native allocator facade, including aliased outputs; windowless
bgfx initialization must use zero physical backbuffer dimensions while images
use separately sized render targets. Episode reset also clears renderer particle,
animation and fog state.

### Initial training result (superseded policy)

PPO consumed real 64x64 RGB and two velocity values, trained on CUDA, exported
embedded ONNX weights and passed numerical PyTorch/ONNX parity. Image
preprocessing runs inside the exported graph. Initial seed: 4103; evaluation
seeds: 100000 through 100019.

| Policy | Decisions trained | Mean return | Goal completions |
| --- | ---: | ---: | ---: |
| Random actions | 0 | -2.2135 | 0/20 |
| Initial PPO | 10,240 | -0.7509 | 1/20 |
| Continued PPO | 50,688 | 3.0074 | 0/20 |

The continuation processed 40,448 decisions in 121.06 seconds (334.13/s),
including simulation/capture and optimizer updates. This is a local single-process
measurement, not a guaranteed throughput target. Resume retains SB3 optimizer
and model state but starts a fresh engine episode. Reusing the same evaluation
seeds makes these exploratory comparisons, not independent statistical evidence.
Higher shaped reward did not translate into goal completion: this is not a
competent NPC. Curriculum/reward design and broader evaluation remain research
work. No additional training was left running.

Historical reports/checkpoints: `build/learning/navigation/`; initial run backup:
`build/learning/navigation-10k/`. This failed policy has been replaced in the
example; the reports remain as evidence rather than being overwritten.

## Project-owned authoring and improved model

The user clarified that architecture and training must be owned by the engine
project, not a navigation-specific external Python program. `demi learn` now
discovers `scripts/learning.lua` (or an explicit task URI), whose `describe()`
contains versioned model/training configuration. The example defines its CNN,
velocity branch, actor/value heads, optimizer, demonstrations and PPO settings
in `scripts/navigation/learning.lua`. The old hardcoded `navigation.py` is removed.

`demi.neural.design` constructs symbolic graphs without executing tensor math.
It uses the standard Lua service registry, including API/stub discovery and
cleanup. The generic PyTorch backend instantiates registered stock modules,
including nested module arguments, and executes the graph. No tensor kernels,
autograd or PPO implementation were written for the engine. LibTorch was
considered, but would require more C++/Lua construction bindings and a training
algorithm integration; the existing PyTorch/SB3 stack supplies these mechanisms.

Tests cover branched dense networks, lazy shape inference, recurrent sequence
export, nested TransformerEncoder modules, scalar embeddings, and exact integer
token IDs. The SB3 adapter deliberately preserves raw observation dtypes rather
than silently applying float conversion/one-hot encoding. Stateful recurrent PPO
was added in the follow-up below. Continuous-action policy export remains
unsupported; arbitrary Python control flow is not represented by the symbolic DAG.

Native environment construction now prepares metadata without taking an initial
observation. This permits learning configuration discovery before the camera
is created; explicit reset retains all observation and terminal-state checks.
CLI inspection needs no camera rendering. The launcher forwards arguments
without a shell, uses the configured interpreter/native module and preserves
worker exit status and Ctrl-C behavior. Checkpoint reuse checks architecture,
policy and optimizer identity; compatible PPO settings and seed changes apply
through SB3's load API. Automatic CPU selection emits a console warning.

### Behavioral qualification

The previous Euclidean-distance reward encouraged approaching a blocked route.
The updated game task supplies wall-aware progress and a training-only teacher.
The teacher completed 10/10 native episodes before training. The policy still
observes only real 64x64 RGB and two velocity values; expert actions and goal
coordinates are never policy inputs. Goal radius, obstacles and random
start/goal distribution are not weakened for evaluation.

- 16,384 teacher-labeled transitions, 16 imitation epochs, then 20,480 PPO
  decisions on CUDA, seed 4103. The budget of 20,000 rounds to full PPO rollouts.
- Evaluation on seeds 200000–200039: learned policy **37/40 (92.5%)**, random
  actions **0/40**. Mean returns are 23.3555 and -1.1665 respectively; returns
  are not comparable to the old reward function above.
- A fresh run after fixing raw dtype preservation reproduced the same results
  and identical exported ONNX SHA-256:
  `80f975530b3215edcabcce994ea70a276c5ca2a070a58dbb9ac20c605f4cdf74`.
  Repeated evaluation on those seeds is a regression check, not another
  independent statistical trial.
- Separate full-size windowed live-play tests on seeds 300000–300004 completed
  **5/5 goals** through asynchronous native CUDA inference. They assert that
  teacher labels are absent. All three native E2E scenarios pass.
- Engine-command checkpoint resume on a separate copy adds a complete 512-step
  rollout, restores optimizer/model state and exports successfully. The
  qualified source model is not replaced by that probe.

Evidence: `build/learning/engine-owned-final/`,
`build/linux-release/engine-owned-final-training.log`,
`build/linux-release/engine-owned-live-e2e.log`, and
`build/linux-release/learning-resume-probe.log`. A working checkpoint is copied
to the example's ignored `build/learning` directory so default engine commands
work. The installed policy is approximately 847 KiB. This is a qualified small
navigation task, not a claim of world-model, memory or language competence.

The final optimized editor, CLI, server, runtime and native Python module build
passes. All 15 focused regression suites pass, including graph authoring,
raw-dtype policy behavior, metadata-only environment construction and Lua API
registry/stub agreement. Evidence: `learning-qualified-build.log` and
`learning-qualified-tests.log` under `build/linux-release`. The updated Linux
bundle cooks the authored task/configuration and model successfully; ordinary
player execution still requires no Python. `git diff --check` is clean.

### Deployment size and remaining targets

CUDA redistributables occupy about 2.5 GiB; the test player bundle is about 3 GiB
uncompressed. Projects without GPU-capable NeuralModel declarations bundle only
base ORT, without optional GPU libraries. Drivers and training tools remain
outside the player bundle. Alternative providers, ARM/Android GPU execution,
clean-machine deployment, zero-copy capture, and robust learned gameplay are
not qualified by this run.

## Stateful policies, world models and NPC scaling

This follow-up keeps authoring in project Lua and engine commands. Dependencies
are pinned to PyTorch 2.9.1, sb3-contrib 2.7.1, TorchRL 0.10.1 and TensorDict
0.10.0; these do not enter player bundles. No new inference backend was added.

### Stateful recurrent PPO

`algorithm.name = RecurrentPPO` selects sb3-contrib's recurrent buffer, sequence
training and masked minibatches. Raw observation dtypes remain intact through
the policy adapter. Actor LSTM architecture is project-owned. ONNX exports
explicit hidden/cell inputs, episode reset flags, logits and next actor state,
with dynamic batch dimensions. Critic recurrence remains training-only.
Evaluation carries state between steps and clears it at episode boundaries.
An optional reset-every-step ablation tests whether state actually matters.

The native delayed-cue example trained 32,768 CUDA decisions: **100/100** held-out
episodes, versus **51/100** for both random actions and erased recurrent memory.
There are six identical blank observations between cue and answer; the target
is not provided during the delay. Checkpoint and sequence ONNX parity tests
cover multiple layers, independent NPCs, partial resets and exact integer inputs.
Artifacts: `build/learning/recurrent-memory`,
`build/linux-release/recurrent-memory-training.log`.

The live scene shares one model across 64 stable NPC rows and retains hidden
and cell tensors on CUDA. Tests verify all 64 answers, reset only 16 rows without
erasing the other 48, and repeat 20 complete groups. All three E2E scenarios pass.

### World-model prediction

`DreamerWorldModel` uses TorchRL's continuous Gaussian RSSM components and
Dreamer model objective, plus stock PyTorch BCE for continuation. Project Lua
owns encoder/decoder/reward/continuation graphs and losses. The generic worker
orchestrates aligned replay sequences and explicit-noise export; this is not a
complete DreamerV3 actor/value/planning implementation.

Replay windows never cross episode resets. Length buckets retain short terminal
episodes without padded fake transitions. Time-limit truncations stay distinct
from absorbing terminations. Checkpoints retain optimizer, counters and RNG;
resume collects fresh episodes. Exported observe/imagine steps accept and return
explicit per-NPC latent state/belief, have dynamic batches, and are verified over
multiple steps and independent/reset rows. Planning state stays separate from
actual posterior state during native correction.

CUDA qualification collected **8,192 real Box2D transitions** and ran **2,000
updates**. With held-out posterior context followed by action-only forecasting,
observation MSE at horizons 1/5/10 was **0.002414 / 0.012089 / 0.033146**, versus
**0.478984 / 0.528620 / 0.575803** for persistence. Reward prediction also improved.
Future observations were targets only. Native ONNX chaining, GPU checkpoint
resume, and nine focused Python checks passed. See the example README and
`build/learning/world-model` for complete metrics/configuration.

The final full-size native world-model E2E passes with CUDA-resident state, but
ORT assigns some graph nodes to CPU. Both assets emit the required load-time
fallback warning; this is mixed execution, not a GPU-only qualification. Exact
node placement was not profiled. The CUDA-only scaling fixture is a separate
workload and must not be used to imply these world exports are GPU-only.

Continuation is explicitly **not behaviorally qualified**. The initial forecast
set had no terminal targets. Broader reset distributions produced terminal
episodes; both unweighted and terminal-weighted experiments failed the
always-continue baseline overall on the additional fixed 100-seed evaluation.
The weighted model's terminal/nonterminal Brier scores were 0.5102/0.0064; its
overall 0.0103 exceeded the constant baseline's 0.00779. Weighting changes score
calibration. Failed experiments remain under `build/learning/world-model-boundaries*`;
original installed forecasting weights/defaults were preserved. No training
continued beyond those bounded experiments.

### Performance and dimensionality

Full distributions and reproducible commands are in
[the scaling benchmark](neural-scaling-benchmark.md). At 11.9M parameters/47.6 MB,
64 individual requests completed at p95 **13.97 ms**, versus **0.690 ms** batched.
This excludes perception/rendering and uses explicit caller-owned state. A live
64-NPC memory scene measured warm Game CPU p95 **0.330 ms** with CUDA-resident
state; presentation interval p95 **6.28 ms** does not qualify strict 165 Hz.
Cold costs, sampled VRAM, process RSS, scope boundaries and startup physics cost
are reported separately. There is no implicit request coalescing or extra weight
copy per NPC. Request wall-time telemetry is available in C++ and Lua.

Gymnasium is a reset/step/space interface, independent of world dimensionality.
`tests/fixtures/learning_episode_3d` verifies actual Jolt sphere movement on all
three axes, vector actions, action validation and deterministic reset through
the existing native episode path. No Python physics or new simulation was added.
Camera capture remains 2D; Camera3D/depth observation and continuous-action
policy export remain separate work. Engine 3D capability is still experimental.

The optimized editor/runtime/CLI/server and native Python bridge build. All
17 focused suites pass (`build/linux-release/recurrent-final-tests.log`), with
the extended 3D episode regression separately rerun successfully. This is not a
whole-repository green-gate claim.

## Primary references

- [ORT CUDA dependencies and I/O binding](https://onnxruntime.ai/docs/execution-providers/CUDA-ExecutionProvider.html)
- [ORT MIGraphX provider](https://onnxruntime.ai/docs/execution-providers/MIGraphX-ExecutionProvider.html)
- [ORT device tensors](https://onnxruntime.ai/docs/performance/device-tensor.html)
- [Gymnasium environment contract](https://gymnasium.farama.org/api/env/)
- [sb3-contrib recurrent PPO](https://sb3-contrib.readthedocs.io/en/master/modules/ppo_recurrent.html)
- [TorchRL RSSM prior](https://docs.pytorch.org/rl/stable/reference/generated/torchrl.modules.RSSMPrior.html)

### Navigation post-physics feedback qualification

The procedural task now finalizes feedback from actual post-Box2D pose once per
fixed tick. This changes reward timing/components; prior training returns do
not measure the same objective. Geometry pools and policy input shapes were
unchanged by this correction. Learning weights remain in the game's Lua source.

A headless native E2E probe selected the 192-layout geometry audit, actual
procedural wall collision/negative-feedback test, and post-physics goal/idempotent
observation test from the example's suite: **3 passed, 0 failed**. It ran a copied
project below `build/neural-feedback-probe`, without camera/policy tests or GPU
execution. This does not replace the full learned-policy live gate.

A state-only task adapter in that generated probe forwards the same navigation
reset/action/observe functions while omitting only the RGB observation space.
Through the real native `EpisodeEnvironment`, three teacher episodes (seeds
4103–4105) reached their goals after 29, 25 and 29 six-tick decisions. All 83
Gym steps checked scalar reward against the change in cumulative component
totals within `1e-7`; each goal bonus was exactly 10 once. A separate 960-tick
no-action episode truncated with `failure_reason = timeout_stalled`, 931 stalled
ticks, zero blocked-intent ticks and no teacher label under disabled supervision.
These probes qualify feedback accounting and native physics integration, not
new learned navigation quality.


### Navigation wall-contact action-mask regression

A separate exact-layout regression reproduces the reported contact at player
`(-0.5, -1.875)`, goal `(-1.5, -2.5)`, occupied cells
`grid8:11.12.14.18.25.26.44.51`. It is not added to the fixed geometry pools.
The local mask uses native collider queries only, with no goal/A* information.
The headless native probe passed **4/4** selected tests: pool geometry audit,
real blocked-wall feedback, one-time post-physics goal feedback, and the new
wall mask. At the reported pose its stop/right/up/left/down mask was
`true,true,true,true,false`, and down remained blocked while up/left remained
available after actual Box2D wall contact. The existing native box query's default 0.06 ground-probe tolerance falsely
rejected lateral escape in the first probe. Both shared box query APIs now
accept an optional finite, nonnegative distance tolerance, retaining 0.06 for
existing callers. Masks request 0 and apply only a 0.015 contact inset; the
example no longer compensates a hardcoded engine-query padding.

This qualifies the query/mask behavior, not learned recovery. The full E2E suite
also requires a newly trained masked policy to reach the goal from that exact
layout, in addition to the existing fresh-pool success gate. Runtime inference
supplies the exported mask input and filters returned scores against the current
mask again so an older asynchronous mask cannot authorize a newly blocked move.
The navigation runtime now requires the masked input signature and five
float32 action scores. Older artifacts fail clearly instead of entering a
legacy-policy fallback. No reward, geometry-pool or goal-radius change accompanies
this action-filter change.

After the shared exact-query API rebuild, the native teacher probe also ran
without a camera/GPU through a state-only adapter of the same task. All 128
training, 32 validation and 32 final-test episodes reached their goals, with zero
endpoint fallbacks and disjoint actual geometry IDs. Across 4182 decisions
(2746/724/712 per pool), every teacher action was legal under the current
five-boolean local mask; stop remained valid. Reward/component delta checks
also remained enabled. The report at
`build/learning/map-teacher-mask-probe/report.json` explicitly records
`observation_keys = ["proprio"]`, so this qualifies native state/physics/mask
compatibility rather than camera images or learned-policy quality.

The additional state-only native teacher probe completed all 192 layouts
(train 128, validation 32, test 32), with zero layout fallbacks. All **4,182**
expert decisions were allowed by the exact-overlap masks; geometry identities
remained disjoint. Evidence: `build/learning/map-teacher-mask-probe/report.json`.
This probe omitted camera capture and policy inference; it verifies that the
local masks preserve the teacher's physical routes, not learned success.

### Masked candidate and oscillation diagnosis

`build/learning/procedural-masked` initialized the earlier procedural recovery
policy with fresh MaskablePPO optimizer/counters, collected 40,960 supervised
recovery states, and refined for 32,768 CUDA steps. It reached **45/64** validation
goals (masked random: **1/64**). The full-window native E2E run passed **7/8**:
fresh-pool live navigation reached **4/5**, but the exact screenshot layout
**failed**. This candidate is not qualified as solving the reported wall case.
Evidence: `/tmp/neural-masked-training.log`, `/tmp/neural-masked-e2e.log`, and
`build/learning/procedural-masked/evaluation.json`.

A synchronous native-camera probe also reproduced the loop, so asynchronous
capture latency is not its main cause. At x=-0.800000, y alternated between
-1.570344 and -1.870344, selecting down/up while the training-only diagnostic
teacher selected right/up. Rewards alternated approximately -0.612/+0.588;
a full cycle was slightly negative, not net-positive reward farming. However,
all 960 ticks recorded **zero stalled ticks** because any change in route
distance, including retreat, reset the stall clock. The trace is preserved at
`build/learning/procedural-masked/screenshot-sync.json`.

The task now credits only new episode-best route-distance improvements and
resets the stall clock only for such improvements. This is an intentional task
objective, not a claim of discount-consistent potential shaping. Obstacle-aware
A* distance is retained; no direct-goal-distance or runtime path fallback is
introduced. Four feedback regressions run through the native Test harness;
the headless geometry/collision/feedback subset passed **8/8**. Older model
returns are not directly comparable after this reward change. A* next-waypoint
changes can still introduce one-off metric jumps at cell boundaries; the
best-distance ledger prevents repeatedly collecting the same drop.

The first best-progress candidate (`build/learning/procedural-progress-ledger`)
used seed 8203, 40,960 recovery demonstrations and 65,536 CUDA PPO decisions.
It reached **46/64** validation goals, but the synchronous screenshot regression
still failed. Its loop now earned only 0.6093 total progress reward, incurred
919 stalled ticks and returned -10.5607 over 960 ticks. This verifies the reward
accounting correction but does **not** verify learned recovery; these weights
were not installed as a solved wall fix. All 18 validation failures were now
reported as stalled timeouts. Further work must address the learned policy or
training distribution, not claim that a reward correction alone solved behavior.

### Local-detour endpoint curriculum

A native numerical probe of the unchanged 128-layout training pool sampled
seeds **8203 through 10000 inclusive** (1798 resets). Ordinary endpoint sampling
produced only **12/1798 (0.67%)** local detours satisfying both Manhattan
distance <=4 and native shortest-path length >= Manhattan+4. Of all routes,
1504 had no excess over Manhattan distance, 258 had excess 2, 30 excess 4,
5 excess 6 and 1 excess 8. This measures sparse local-detour supervision; it
does not establish that distribution alone caused the observed learned loop.

The project now enables `context.detour_curriculum` only for training. Half the
reset seeds request local detour endpoints; the parity flips on each traversal
of the 128-layout pool so a layout is not permanently assigned one mode. Native
A* enumerates at most 2016 unordered pairs on the originally selected geometry,
filters by the stated criterion, then deterministically chooses a pair and
orientation. Missing qualifying pairs retain the exact ordinary endpoints and
report `pair_mode = "detour_unavailable"`. Geometry selection, validation/test
endpoints, goal radius and action space remain unchanged.

On the same 1798 seeds, **638** resets selected explicit detours and **261**
requested detours were unavailable; **899** resets used the ordinary half.
Including seven qualifying pairs from ordinary sampling, total qualifying
coverage increased to **645/1798 (35.87%)**. Route-length excess counts became
996 at zero, 149 at 2, 542 at 4, 99 at 6, 11 at 8 and 1 at 10.
The state-only native teacher then completed **128/128** resets for seeds
8203..8330, including **45/45** selected detours. All **2845** teacher actions
were valid under the current exact Box2D action masks. No camera, GPU training
or policy inference was used in these probes.

Evidence is generated below `build/learning/navigation-detour-distribution/`
(`before.json`, `after.json`, `teacher.json`). The authored numerical adapters
are `scripts/tests/layout_probe.lua` and `scripts/tests/teacher_probe.lua` in
the navigation example. `scripts/tests/detour_cases.lua` checks native route
criteria, seed determinism, unchanged geometry and evaluation endpoints, missing
pair fallback, and game RNG preservation. These qualify curriculum selection
and teacher feasibility, not a learned model or the screenshot regression.

### Rejected spatial/six-sensor architecture experiment

After the detour-only candidate still failed the exact wall case, an experiment
preserved 16x16 spatial features with padded 3x3 convolutions, channels 16/32/32
and strides 2/2/1. Its 8192 flattened image features joined six explicit values:
`[vx/3, vy/3, player_x/5, player_y/5, goal_x/5, goal_y/5]`. Both heads used
128/128 units. Fresh warmup collected 32768 teacher states with 12 epochs and
two 16384-state recovery rounds with 8 epochs each.

CPU graph and numerical native sensor-packing checks passed. At that point,
the headless native subset passed 11/11, including a temporary shared-sensor
case; that run excluded camera capture and learned inference. Its historical
log remains `/tmp/neural-headless-contract-probe.log`. These plumbing checks did
not establish better observations or learned behavior. The trained spatial
candidate reached **42/64** validation goals versus the earlier masked
candidate's **45/64**, and still failed the exact wall regression. Even after
an explicit step-zero flush, all four examined candidates failed that case.
There is no measured evidence that this architecture change helped.

The speculative architecture and extra sensor/helper surface were reverted.
Current source again uses unpadded 3x3 stride-2 convolutions with channels
32/64/64, two normalized velocity inputs, 256/128 actor and critic heads, and
65536 initial teacher transitions over 20 epochs. The prior two-sensor installed
asset is compatible again. Reward-ledger, deterministic detour curriculum and
masking changes remain. Rejected experimental weights were not installed as a
solved wall policy; no new learned qualification is claimed.

### Training camera obstacle visibility defect

An independent audit of the actual `DemiEnv` camera path found that dynamically
enabled interior walls were absent from training RGB despite native physics
and teacher routes containing those obstacles. This was not limited to the
copied screenshot fixture: unchanged-project training seeds 8203, 8204 and 8203
again showed zero brown pixels in all 5, 9 and 5 occupied-cell patches, while
outer walls remained visible (448 brown pixels in each 64x64 image). Raw images
are below `build/learning/navigation-camera-audit/`.

`tests/learning_navigation_camera_tests.py` now exercises the real native
training camera on those resets and checks every occupied and free cell center.
It fails on the affected build at layout `grid8:11.22.34.43.44`, cell (3,1),
with 0/9 expected wall-color pixels. It is registered as a GPU/camera learning
test. `scripts/tests/camera_cases.lua` provides the corresponding main-runtime
capture check across test-pool layout resets. Training and architecture
interpretations must remain suspended until actual camera imagery is corrected
and both observation paths pass these visibility regressions.

### Corrected-reset retraining result and remaining failure

After the native reset-publication fix, `procedural-reset-fixed` initialized
compatible earlier weights, collected 40,960 recovery samples with the detour
curriculum, and ran 32,768 CUDA PPO decisions (seed 20403). It reached **43/64**
validation goals; masked random reached **1/64**. The exact screenshot case
still failed in synchronous native stepping, alternating horizontal movement
between x=-0.5 and x=-0.8 near y=-1.575. It accumulated 925 stalled ticks and a
-10.57 return, so the loop is no longer escaping the stall penalty or repeatedly
collecting approach credit. These weights were **not installed**. Evidence:
`build/learning/procedural-reset-fixed/{evaluation,screenshot-sync}.json`.

The reset, query and reward regressions are fixed, but learned recovery on the
reported layout remains unresolved. Retain the failing learned E2E assertion;
do not lower its goal threshold or introduce runtime A*/random escape and call
that neural improvement. No source architecture change from the rejected
six-sensor experiment remains. The installed asset is the earlier MaskablePPO
candidate and must be treated as an experimental, imperfect policy.
