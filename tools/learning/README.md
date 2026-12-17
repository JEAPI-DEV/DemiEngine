# Real-engine learning bridge

`DemiEnv` adapts the native `EpisodeEnvironment` to Gymnasium. Lua owns task
rules and rewards; C++ owns scene loading, fixed stepping, physics, seeded random
state, isolated writable storage and real camera rendering. Python receives
named observations and chooses actions. There is no Python replacement world.
The navigation project authors its CNN, velocity features and MaskablePPO settings in Lua.

Install `pybind11` and `requirements-training.txt` in a developer virtual
environment, with the GPU-enabled PyTorch build appropriate to your machine.
Then configure the engine once:

```sh
cmake --preset linux-release -DDEMI_BUILD_LEARNING=ON \
  -DPython3_EXECUTABLE="$PWD/tools/learning/.venv/bin/python"
cmake --build --preset linux-release --target _demi_learning demi
```

The engine finds its native module and worker automatically; normal authoring
does not need `PYTHONPATH` or a separate Python command. `--python` is available
to explicitly override the configured interpreter.
`--device cuda` refuses to silently train on CPU; `auto` selects CUDA when
available and warns when it selects CPU. ONNX inference is independent of the
PyTorch training device.

The engine CLI starts the generic worker with the selected Python environment:

```sh
./build/linux-release/demi learn inspect --project examples/neural_navigation
./build/linux-release/demi learn train --project examples/neural_navigation --device cuda
./build/linux-release/demi learn train --project examples/neural_navigation --python tools/learning/.venv/bin/python --resume --steps 40000
./build/linux-release/demi learn evaluate --project examples/neural_navigation --python tools/learning/.venv/bin/python --episodes 20
./build/linux-release/demi learn export --project examples/neural_navigation --python tools/learning/.venv/bin/python --install
```

The default task is `script://scripts/learning.lua`; `--task` selects another
project module. Its `describe().learning` owns the model graph, PPO parameters,
optimizer, optional demonstration warmup, environment stepping/camera and export
asset ID. Python supplies generic PyTorch, SB3 and ONNX computation. It contains
no example-specific topology, task rules, dimensions or paths. Artifacts default
to the project's ignored `build/learning` directory; `--output` overrides it.

`demi.neural.design` constructs an ordered tensor graph in Lua. Named inputs
specify dtype and shape excluding batch. `graph:layer` instantiates stock
`torch.nn` modules using constructor keyword arguments; it does not evaluate
Python source. Constructor arguments can include nested `{module, kwargs}`
descriptors, such as a TransformerEncoderLayer inside a TransformerEncoder.
`graph:op` supplies tensor layout, conversion, arithmetic,
concatenation, reshape, reduction and tuple selection. Multi-input branches and
recurrent modules over explicit sequence inputs are supported. Stateful recurrent
PPO uses sb3-contrib; RSSM world-model training uses TorchRL.
The policy feature output must have shape `[batch, features]`. Actor and critic
heads are project configured. This worker trains and exports PPO, MaskablePPO and RecurrentPPO
policies for Discrete action spaces; generic tensor graphs and runtime ONNX
inference are independent of that trainer limitation. Export support depends on PyTorch/ONNX support for
the selected modules; constructing a Transformer does not guarantee ONNX
export support for every attention variant. Native exported input dtypes are
float32, int64, uint8 and bool. Other PyTorch dtypes may be used internally.
The worker validates the exported graph and compares its
outputs against PyTorch before installation.

Image preprocessing belongs in the graph. The navigation graph receives raw
uint8 NHWC camera bytes, transposes and normalizes them on the selected provider,
and combines image features with velocity. SB3's automatic image normalization
is disabled. The SB3 policy adapter passes original tensor dtypes to the graph,
including exact int64 token IDs. Scalar inputs use `shape = {}`; Discrete
observations remain raw IDs and are not implicitly one-hot encoded. Use an
explicit Embedding layer when appropriate. Goal coordinates and teacher actions
never become navigation policy inputs.
The optional demonstration stage uses only the task's training-only
`info.expert_action` label; subsequent PPO uses ordinary task rewards.

`train --resume` restores SB3 parameters, optimizer and counters. `--steps` means
additional decisions and rounds up to complete rollouts. It starts a fresh
episode. Training exports an ONNX model and evaluates deterministic policy and
random actions on identical seeds starting at 200000. Fixed reused seeds provide
an exploratory comparison, not independent generalization evidence. A training
budget or successful plumbing test does not establish competence: inspect
`evaluation.json` success rates and returns. The environment is a real native
world, with actual rendering, physics and per-episode writable storage. Process
workers must use spawn and own separate graphics hosts.

`--install` uses the native asset importer/reimporter with the project-owned
asset ID. Model weights are embedded in ONNX; adjacent contract metadata records
raw input shapes and dtypes. CPU ONNX parity checks verify numerical export
correctness; native inference tests qualify GPU execution independently. Runtime
provider choice and CPU fallback remain ordinary `NeuralModel` asset settings.

## Legal actions and weight initialization

Set `algorithm.name = "MaskablePPO"` to use sb3-contrib's action-masked PPO.
The task must return `info.action_mask` after reset and every step: a boolean
array with one entry per Discrete action and at least one valid action.
`DemiEnv.action_masks()` validates and exposes that latest task result to the
library. Keep a stop/wait action valid when the game allows it. Masks describe
current legal actions or local physical affordances; they must not encode expert
answers or hidden targets. They constrain available actions and do not teach
route planning by themselves.

Training, demonstration batches and deterministic evaluation use the same masks.
The random evaluation baseline also samples only allowed actions; reports mark
`action_masking = true`. Demonstrations retain each observation's mask separately
from its expert label and reject a label forbidden by that mask. ONNX exports
accept an additional boolean `action_mask` of shape `[batch, actions]` and return
logits with forbidden actions set to `-1e8`. Runtime callers must supply the mask
for the same current observation and retain at least one valid action per row.
The model's raw observation dtypes and preprocessing graph remain unchanged.

To initialize a new algorithm from compatible policy weights, use a new output
directory:

```sh
./build/linux-release/demi learn train --project examples/neural_navigation \
  --initialize-from examples/neural_navigation/build/old-policy \
  --output examples/neural_navigation/build/masked-policy --device cuda
```

The source can be a checkpoint directory or `ppo.zip`; its adjacent
`learning.json` must match the current model and policy architecture. For example,
PPO weights can initialize MaskablePPO while the library creates a fresh optimizer
and timestep counter. This is distinct from `--resume`, which restores optimizer
state and counters for the same algorithm; the two options cannot be combined.
When disjoint identity auditing is enabled, initialization requires and carries
forward the source `training-identities.json`, so prior training layouts cannot
be reported as unseen evaluation data. `training.json.initialization` records the
source and confirms that optimizer/counters were not restored. Initialization
applies to policy checkpoints, not world-model training.

## Stateful memory and world models

```sh
./build/linux-release/demi learn train --project examples/neural_memory --device cuda
./build/linux-release/demi learn export --project examples/neural_memory --install
./build/linux-release/demi learn train --project examples/neural_world_model --device cuda
./build/linux-release/demi learn export --project examples/neural_world_model --install
```

Set `algorithm.name` to `RecurrentPPO` or `DreamerWorldModel` in project Lua.
The memory example defines a two-layer actor LSTM through `policy.recurrent`.
Recurrent evaluation carries hidden/cell states and resets on new episodes;
optional `evaluation.ablate_memory` compares against resetting every step.
Shuffled demonstration warmup is not sequence-aware and is rejected for this
algorithm. Exported actor states are `[layers,batch,hidden]`, with a per-row
boolean reset input. All exporters support dynamic batches. Keep batch row
identity stable and retain returned state tensors instead of reading them back.

The world-model example defines encoder/decoder/reward/continuation graphs,
continuous RSSM dimensions, losses and collection/update budgets. It trains
prediction, not a full Dreamer actor/planner. Replay preserves episode boundaries
and keeps short terminal episodes in separate sequence-length buckets. Evaluation
uses posterior context followed by action-only prior forecasts against persistence
and untrained baselines. Native observe/imagine exports take explicit latent
state, belief and noise; zero noise selects means. See the example README for
prediction results and the unsuccessful continuation-calibration experiments.

World-model `--steps` means collected transitions, while `training.updates`
controls optimizer updates. Resume restores parameters, optimizer, counters and
random states before collecting fresh episodes. Both Discrete and vector Box
actions are supported for world models; policy export is still Discrete-only.

Gymnasium itself is independent of 2D/3D. The native loop steps Box2D and Jolt;
`tests/fixtures/learning_episode_3d` qualifies actual three-axis dynamics and
continuous state/action values. Current visual capture is Camera2D only.

Performance evidence is in [the scaling report](../../docs/neural-scaling-benchmark.md).
It distinguishes inference-only batches, live game work, cold initialization,
presentation waits and camera costs that have not been measured for many NPCs.

## Stage installed CUDA runtime wheels

For native CUDA inference and Linux packaging, the engine needs NVIDIA runtime
libraries independently of PyTorch's Python import initialization. After the
CUDA wheels are installed in the active environment, stage only their approved
shared libraries and legal documents into an ignored build directory:

```sh
python tools/learning/prepare_cuda_runtime.py --output build/learning/cuda-runtime
```

This prints a `DEMI_NEURAL_GPU_LIBRARY_DIRS` distribution root for CMake and an
`LD_LIBRARY_PATH` assignment for native tests. Despite its name, the CMake option
expects roots containing `lib/`, `LICENSE` and `ThirdPartyNotices.txt`, rather
than bare library directories. Keep the ONNX Runtime SDK's own `lib` directory
on the native library search path too. The helper reads installed distribution
metadata, downloads nothing, and excludes GPU drivers, toolchains, Python and
Torch. It refuses an existing output directory, missing libraries/legal notices
or conflicting shared-library basenames. The generated notices retain wheel
versions and SHA-256 hashes; full wheel legal documents are retained in LICENSE.
A staged runtime is developer build data; do not commit it into source assets.
