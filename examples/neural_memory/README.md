# Delayed cue memory

This native Lua episode shows one random binary cue on reset, then six blank
observations, then asks the policy to repeat the cue. Only the final action is
rewarded. A policy that only sees the current observation cannot infer the
answer above chance; the recurrent actor must carry the cue through its state.
The target stays in the task and never enters the observations during the delay.

The feature graph, two-layer LSTM size, actor/critic heads, optimizer, recurrent
PPO settings and environment limits are authored in `scripts/learning.lua`.
Training uses sb3-contrib's sequence rollout and masked minibatch implementation.
There is no Python copy of this task.

```sh
./build/linux-release/demi learn inspect --project examples/neural_memory --task script://scripts/learning.lua
./build/linux-release/demi learn train --project examples/neural_memory --task script://scripts/learning.lua --device cuda
```

Use `demi learn --help` for the current command options. Training writes below
`build/learning/` in the project. The exported model takes the raw `signal`,
`h_in`, `c_in`, and boolean `episode_start` tensors, and returns `logits`,
`h_out`, and `c_out`. State shape is `[2, batch, 32]`. Each NPC owns its own
hidden and cell state; begin episodes with `episode_start=true`, carry both
outputs into the next tick, and reset after termination or truncation.
Batching concatenates observation tensors on axis 0 and states on axis 1.

This is a bounded memory probe, not evidence of general NPC intelligence.

The included actor trained for 32,768 CUDA decisions and completed 100/100
held-out episodes. Random actions and resetting its state every step both
completed 51/100, showing that the retained state is doing useful work. Native
64-NPC tests pass, including partial resets and repeated groups. See
[performance qualification](../../docs/neural-scaling-benchmark.md) for
inference-only and full-runtime measurements and their limits.

After training, export/install and run the native 64-NPC scene:

```sh
./build/linux-release/demi learn export --project examples/neural_memory --task script://scripts/learning.lua --install
./build/linux-release/demi run --project examples/neural_memory
./build/linux-release/demi test linux --project examples/neural_memory
```

The 8x8 grid shows a blue/orange cue, a gray blank delay, and green/red recalled
answers. `scripts/runtime.lua` loads one shared model and asynchronously submits
one 64-row batch at a six-fixed-tick decision cadence. Stable entity IDs own the
row order; hidden/cell output tensors feed the next request directly without
CPU readback. Only the 64 pairs of action logits are read to CPU. No update waits
for native completion. A slow inference defers the next decision rather than
building a queue or silently dropping an action.

The second E2E probe resets 16 rows after three decisions and flips only their
cues. The remaining 48 must retain their original memory; each of the reset rows
must answer its new cue after its own complete blank delay. Per-row reset uses
`episode_start`, while request cancellation/epoch applies to the whole batch.
The training clock and live controller run in separate task contexts. This
small learned-memory integration probe complements the larger synthetic native
scaling benchmark; neither establishes a complete game's 165 Hz frame budget.

A third E2E case repeats 20 complete 64-NPC groups, providing a bounded active
workload for full-window runtime frame profiling. It checks all answers each
round while the ordinary update loop continues polling asynchronous results.
