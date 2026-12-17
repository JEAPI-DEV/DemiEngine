# Native multi-agent neural scaling qualification

Measured 2026-11-06 on NVIDIA GeForce RTX 3070 Ti Laptop GPU (8 GiB), Linux,
CMake `linux-release` (Release), ONNX Runtime 1.23.2 CUDA provider, no CPU
fallback. This is an inference microbenchmark, without a game, Lua, camera
capture, rendering, training, observation preprocessing or gameplay action
application. It does not qualify a complete game against the 165 Hz / 6.06 ms
frame budget.

## Reproduce

The original seeded fixture is a 5,634,562-byte untrained policy: three
convolutions (32/64/128 channels), a 256-feature linear projection, explicit
256-float recurrent state combined with the vision features, and eight output
action values. Inputs are float32 NCHW 64x64 RGB images plus named state. The
state update is a tanh linear recurrent cell, not a trained navigation policy
or a general NPC intelligence benchmark. All four input/output tensors share a
dynamic leading `agents` dimension. Generate with the existing training
interpreter; no models or data are downloaded:

```sh
tools/learning/.venv/bin/python tests/fixtures/neural/create_scaling_model.py
cmake --build --preset linux-release --target demi-neural-scaling-benchmark
LD_LIBRARY_PATH="$PWD/.cache/neural-sdk/cuda-runtime/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
  ./build/linux-release/demi-neural-scaling-benchmark build/neural-scaling/scaling.onnx
```

The executable fails unless CUDA is selected with CPU fallback disabled. One
immutable model/session is shared by every agent. Individual submissions use
two workers and an explicit capacity of 64; the production default remains
16 physically pending requests and rejects excess admission. No actions are
silently dropped. Images are uploaded once; each returned state tensor becomes
the next request's GPU input. The benchmark never reads state to CPU. Actions
are explicitly read back after synchronized completion and timed separately.

Each case runs 20 warmups followed by 200 sequential decision rounds. The
first round is reported separately. Individual mode submits one request per
NPC; batch mode submits one `[agents, ...]` tensor containing all independent
rows. The caller owns row-to-NPC mapping and must preserve that mapping when
applying actions, resetting NPC state or removing NPCs. The fixture's recurrent
and image operations do not mix rows. The batch uses one cancellation/epoch
boundary; use individual requests if independent cancellation is required.

## Results

All times below are milliseconds. Each entry is p50 / p95 / p99 / maximum.
`Complete` is wall time from the beginning of the submission round through all
requests' synchronized native output completion and native result retrieval;
it includes queueing. It is not a device-only GPU event measurement.

| Agents | Submission | Main-thread submit | Complete | Explicit action readback |
| --- | --- | --- | --- | --- |
| 1 | individual | .00258 / .00391 / .00550 / .00585 | .194 / .282 / .429 / .461 | .0111 / .0183 / .0264 / .0321 |
| 8 | individual | .00726 / .0142 / .0217 / .0272 | .837 / .997 / 1.23 / 1.83 | .0681 / .0951 / .118 / .123 |
| 8 | batch | .00264 / .00468 / .00668 / .00718 | .210 / .299 / .493 / .498 | .0113 / .0176 / .0248 / .0249 |
| 32 | individual | .0346 / .0528 / .0772 / .257 | 3.08 / 3.43 / 3.62 / 3.76 | .274 / .319 / .408 / .439 |
| 32 | batch | .00316 / .00531 / .00838 / .0138 | .286 / .321 / .395 / .503 | .0153 / .0215 / .0374 / .0415 |
| 64 | individual | .0677 / .0871 / .106 / .120 | 6.19 / 6.91 / 7.25 / 7.31 | .539 / .631 / .712 / .715 |
| 64 | batch | .00277 / .00520 / .00936 / .0105 | .467 / .503 / .548 / .633 | .0121 / .0256 / .0383 / .0417 |

At 64 individual requests, per-request queue wait was 3.01 / 5.74 / 6.25 /
7.05 ms and synchronized execution was .182 / .243 / .322 / .580 ms. A single
64-row batch reduced queue wait to .00850 / .0122 / .0296 / .0756 ms, with
execution .445 / .474 / .519 / .588 ms. This points to repeated small native
executions and queueing, not a need to copy weights per NPC or add hidden state
caches. Explicit batching uses ONNX Runtime's existing tensor and kernel
scheduling; no custom neural scheduler or CUDA kernels were introduced.

Model load took 560 ms. First-ever inference took 348 ms. First use of batch
shapes 8, 32 and 64 took 34.6, 11.3 and 4.03 ms respectively. Load, provider
initialization and representative shape warmup belong outside latency-sensitive
gameplay. These cold costs are excluded from the steady distributions, not
hidden by them.

Process RSS after warmup versus after 200 measured rounds was unchanged in
most cases, with at most 4 KiB growth. RSS rose from about 706 MiB at batch1
to 751 MiB after the batch64 case as shapes/allocator arenas were introduced.
This is process host RSS, not VRAM or proof of indefinitely bounded allocator
memory. The fixture's weights are shared, persistent state uses 1 KiB per NPC,
and this probe does not read/re-upload recurrent state or retain a request
history. VRAM was not sampled in this run.

## Larger 11.9-million-parameter policy

A second original fixture uses `--hidden-size 1536`, producing 11,906,632
parameters and a 47,628,806-byte ONNX model. The same convolutional encoder now
projects to 1536 features and combines those with a 1536-float per-NPC state.
This falls within the proposed 3.3–14 million parameter model range, without
claiming trained behavior or matching every layer of the world-model blueprint.
No trained weights or larger model are checked into source; generate below
`build/`:

```sh
tools/learning/.venv/bin/python tests/fixtures/neural/create_scaling_model.py \
  build/neural-scaling/scaling-large.onnx --hidden-size 1536
LD_LIBRARY_PATH="$PWD/.cache/neural-sdk/cuda-runtime/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
  ./build/linux-release/demi-neural-scaling-benchmark build/neural-scaling/scaling-large.onnx
```

Same hardware, Release build, two workers, capacity64 and 20 warmups / 200
measured rounds. A separate `nvidia-smi --query-compute-apps=pid,used_memory`
monitor sampled this benchmark PID approximately every 200 ms. No training,
rendering or other GPU tests ran concurrently. All entries are p50 / p95 / p99 /
maximum milliseconds:

| Agents | Submission | Main-thread submit | Complete | Explicit action readback |
| --- | --- | --- | --- | --- |
| 1 | individual | .00308 / .00408 / .00819 / .0100 | .329 / .352 / .371 / .392 | .0151 / .0211 / .0357 / .0360 |
| 8 | individual | .0106 / .0184 / .0266 / .0282 | 1.73 / 1.95 / 2.11 / 2.16 | .0687 / .0903 / .125 / .150 |
| 8 | batch | .00277 / .00608 / .00711 / .00967 | .349 / .399 / .424 / .589 | .0122 / .0207 / .0324 / .0354 |
| 32 | individual | .0375 / .0532 / .0594 / .0614 | 6.81 / 6.98 / 7.30 / 7.70 | .248 / .305 / .394 / .411 |
| 32 | batch | .00294 / .00527 / .00732 / .0111 | .444 / .493 / .621 / .638 | .0127 / .0198 / .0281 / .0434 |
| 64 | individual | .0690 / .102 / .143 / .150 | 13.7 / 14.0 / 14.3 / 14.4 | .568 / .732 / .818 / .832 |
| 64 | batch | .00259 / .00536 / .00657 / .00749 | .643 / .690 / .707 / .808 | .0124 / .0169 / .0252 / .0286 |

At 64 individual requests, queue time was 6.69 / 12.7 / 13.2 / 13.9 ms and
native synchronized execution .420 / .450 / .492 / .727 ms. At batch64 these
were .00724 / .0283 / .0347 / .0658 ms and .624 / .649 / .665 / .710 ms.
The warmed batch64 completion p95 is approximately 20 times lower than the
individual-request p95. The 32-individual-request case already exceeds the
entire 6.06 ms frame budget; asynchronous batch64 still requires an integrated
game measurement to establish total frame cost.

Model load took 382 ms; first inference 192 ms. Cold batch8/32/64 shape costs
were 19.7 / 10.3 / 4.70 ms. Host RSS at the first warmed case was 775 MiB,
reaching 816 MiB at the final case as allocator shapes were introduced. Within
individual warmed cases RSS growth was zero except 8 KiB for individual8.
GPU process memory had 27 samples ranging from 252 to 338 MiB. This sampled
maximum can miss shorter peaks; it is neither continuous allocator telemetry
nor a platform-independent VRAM budget. Persistent recurrent state is 6 KiB
per NPC and stays resident, with no state readbacks in either submission mode.

## Runtime diagnostics and limits

`InferenceOperation::timing()` reports queue and synchronized execution wall
time independently of the frame profiler. `executionComplete` distinguishes
physical retirement from early logical cancellation. Timing publication is
protected by the request mutex. `Neural.submit` is a main-thread profiler scope;
`Neural.pending_at_submit` is an admission-time gauge. Background work does not
write into the frame-thread-only profiler. Tests verify that completed native
requests publish nonnegative telemetry alongside the existing cancellation,
epoch, ownership and recurrent-state checks.

At 64 individual requests even this modest inference-only p95 exceeds the
entire frame budget before rendering or gameplay. A batched case leaves more
budget but does not guarantee whole-game frame time. Use representative
trained models, real observations and game profiler captures before selecting
NPC counts and decision frequency. Keep asynchronous results explicit, retain
the previous safe action or stop while waiting, and retry/back off on full
admission rather than discarding critical decisions. Explicit batching changes
request granularity; it does not relax sequence, epoch or per-NPC state rules.

## Integrated native 64-NPC memory scene

A subsequent visible Linux Release run of `examples/neural_memory` passed all
three native E2E cases: all 64 independent delayed cues, partial reset of 16 rows
without corrupting the other 48, and 20 repeated complete groups. This used the
66,525-byte trained recurrent memory policy, not the 47.6 MB synthetic policy.
The scene contains 64 rendered NPC sprites, one shared model, a 60 Hz fixed
simulation, and one asynchronous 64-row decision every six fixed ticks. The
controller retains the hidden/cell state tensors and explicitly reads only the
action logits. It never waits for inference inside an update.

Artifacts from the successful run:

- `build/linux-release/neural-memory-final.csv`
- `build/linux-release/neural-memory-final-e2e.log`
- `build/linux-release/neural-memory-final-summary.json`
- `examples/neural_memory/build/linux/qualification/qualification.json`

The captured backbuffer was 2560x1349 at a reported 165 Hz desktop refresh,
with the window focused. This final capture ran without concurrent GPU
training/export verification.
The one-time runtime log explicitly reports `Memory inference provider: cuda;
recurrent state device: cuda`. An earlier capture overlapped export verification
and is superseded here. Exclude the first three seconds for startup/warmup
based on cumulative `Frame.interval`, not a guessed frame count: the retained
span is frames 468–2971, 2504 frames covering 15.23 seconds. This is the
contiguous active workload through the last marked active frame, including
render-only frames between fixed simulation ticks. It contains 914 explicitly
marked active fixed-tick frames and 153 real `Neural.submit` frames, rather than
an idle scene after inference completed. There were 179 submissions across the
complete run. The phase scopes distinguish loading, active work and idle time.

Game CPU below is `Frame.update + Render.prepare_cpu`, matching existing native
profiling helpers. It excludes backend/presentation waits. Each entry is p50 /
p95 / p99 / maximum milliseconds:

| Work measured | Samples | p50 | p95 | p99 | Maximum |
| --- | --- | --- | --- | --- | --- |
| Game CPU, full retained active span | 2504 | .120 | .330 | .493 | 1.517 |
| Game CPU, marked active fixed-tick frames | 914 | .189 | .442 | .543 | 1.517 |
| Game CPU, inference-submission frames | 153 | .281 | .440 | .520 | .584 |
| `Neural.submit`, actual submission frames | 153 | .00977 | .0158 | .0263 | .0747 |
| Render preparation CPU, retained span | 2504 | .0628 | .109 | .145 | .205 |
| Renderer `Graphics.gpu`, retained span | 2504 | .341 | .346 | .350 | .485 |
| Renderer 2D GPU view, retained span | 2504 | .0266 | .0274 | .0290 | .0319 |
| `Frame.total`, retained span | 2504 | 5.863 | 5.998 | 6.072 | 17.038 |
| Presentation/frame interval, retained span | 2504 | 6.079 | 6.281 | 6.394 | 17.421 |
| Backend frame-advance wait, retained span | 2504 | 5.695 | 5.880 | 5.949 | 16.829 |

The renderer's GPU timers measure bgfx rendering, not the separate ONNX Runtime
CUDA compute stream. They must not be added to, or substituted for, the native
synchronized inference distributions above. Low Game CPU cost establishes that
the asynchronous shared-batch scene remains responsive in this probe. It does
not establish strict delivery of every frame within 6.06 ms: presentation
interval p95 was 6.28 ms, with a 17.4 ms maximum, and frame advancement dominates
the measured total-frame wait.

The complete capture's maximum update, 10.316 ms, occurred on startup frame 0.
`Physics3D.step` accounted for 9.617 ms; the memory-loading scope was .516 ms.
The first ready/loading update at frame 32 took 2.086 ms, including 2.009 ms
in the memory controller. These scopes do not isolate initial tensor upload separately, so this evidence does not
justify changing that transfer path or attributing the 10.3 ms startup to it.
The maximum retained update was 1.478 ms, including a 1.424 ms active-controller
scope; no deeper readback/submission/GC attribution was captured for that spike.

Process RSS in the retained span ranged from 946,479,104 to 946,659,328 bytes,
about 903 MiB, a range of 176 KiB across repeated groups. This includes the
native runtime, renderer, ONNX Runtime and their allocators. It is not per-NPC
memory or VRAM. The original failed capture is excluded: scene script execution
and an E2E `require` initially created separate module instances. A thin scene
controller now requires the same domain module as the tests; the successful
3/3 run verifies the actual live group rather than a disconnected test object.
