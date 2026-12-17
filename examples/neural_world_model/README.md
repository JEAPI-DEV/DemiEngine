# Native recurrent world prediction

This experiment learns a continuous stochastic recurrent state-space model
(RSSM) from real DemiEngine/Box2D transitions. Lua owns the moving body, actions,
observations, reward, episode rules, encoder/decoder/head graphs and training
parameters. Python computes TorchRL's Dreamer model objective and PyTorch
optimizer updates. It does not simulate a second world.

```sh
./build/linux-release/demi learn inspect --project examples/neural_world_model
./build/linux-release/demi learn train --project examples/neural_world_model --device cuda
./build/linux-release/demi learn evaluate --project examples/neural_world_model
./build/linux-release/demi learn train --project examples/neural_world_model --resume
./build/linux-release/demi learn export --project examples/neural_world_model --install
```

The model predicts the next position, velocity, reward and continuation from an
explicit stochastic latent state, deterministic recurrent belief and action.
The project supplies an MLP encoder for four state values. Other projects can
supply a camera-backed uint8 observation and a convolutional encoder through the
same tensor graph interface. Camera observations must be declared both in the
native task space and environment camera configuration; normalization belongs
in the encoder graph. Reconstruction targets are explicitly named and scaled
in `world_model.targets`; decoder `prediction` concatenates flattened targets
in that order.

`--steps` collects additional real native transitions; project
`training.updates` sets gradient updates per invocation. Replay contains bounded
complete episode arrays and samples contiguous windows without crossing reset
boundaries. Short episodes remain eligible through batches grouped by their
actual sequence length; replay never pads them with invented transitions. Each stored transition aligns `observation[t]`, `action[t]`,
`reward[t+1]` and `observation[t+1]`. Time-limit truncation ends the replay episode
but retains continuation=1; an absorbing termination sets continuation=0.
Training samples initialize state at the sampled window and condition on its
first observation. Checkpoints restore parameters, optimizer, counters and RNG
states; resumed jobs collect fresh episodes rather than persisting old replay.

`evaluation.json` compares trained, untrained and persistence forecasts on held-out
native episode seeds. Models observe five context transitions, then predict
1/5/10 steps using only actions and prior state; future observations are loss
targets and never fed back into those forecasts. Inspect the actual metrics;
a successful training command alone does not establish useful prediction.

Export creates `world_observe.onnx` and `world_imagine.onnx` plus tensor contracts.
Every input and output has a dynamic leading batch dimension, so independent
NPCs can share a submission. Batch state rows stay independent; `is_first`
resets selected rows only. Both take `state`, `belief`, one-hot `action` and
caller-owned `noise`; initialize
state and belief with zeros. Observe first advances the previous latent state
with the action, then corrects it using the resulting named observation. Imagine
advances without an observation. Returned `next_state` and `next_belief` become
the following step's state. Zero noise selects distribution means; nonzero
standard-normal noise requests stochastic sampling. Each export is checked
against PyTorch over two chained steps and two independent NPC rows before
installation; batched outputs also match running each NPC independently. Observe inputs use `observation_` prefixes to distinguish them from latent
state names. Set `is_first=true` for the reset observation to assimilate it with
zero belief (the action is ignored), then `is_first=false` for transitions.

This is a TorchRL continuous RSSM world-model experiment. It trains no actor,
critic, planner or DreamerV3 agent. The first task has vector observations;
visual-world-model competence is not established by this example.

The included ONNX assets were trained on CUDA with 8,192 native transitions and
2,000 updates (PyTorch 2.9.1, TorchRL 0.10.1). Twelve held-out seeds starting at
200000 produced these observation MSE values; predictions average the four
state dimensions and use 96/96/84 forecasts at horizons 1/5/10:

| Horizon | Trained | Persistence | Untrained |
| --- | ---: | ---: | ---: |
| 1 | 0.002414 | 0.478984 | 1.093438 |
| 5 | 0.012089 | 0.528620 | 1.179222 |
| 10 | 0.033146 | 0.575803 | 1.174196 |

Reward MSE at those horizons was 0.0620/0.2991/0.6752, compared with
0.0719/0.8966/1.7209 for reward persistence. All 900 continuation targets in
these forecasts were nonterminal, so continuation prediction on absorbing
terminations is not qualified by this run. Reports include target counts and
an always-continue baseline to make that limitation visible.

`demi test linux --project examples/neural_world_model` runs a native inference
probe that loads both installed assets and chains observe, imagine and observe
correction using returned recurrent tensors. This probe passed on Linux;
Android is not qualified here. The Python regression suite additionally checks
episode boundaries, terminal versus truncation labels, no future-observation
assimilation, optimizer/counter resume and two-step PyTorch/ONNX parity.

A separate boundary qualification broadened reset positions from `[-1, 1]` to
`[-3.6, 3.6]` through the task's `context.reset_extent`, without replacing the
included weights. Each fresh run used the same 8,192-transition/2,000-update
budget. The collected data contained 138 episodes, including 69 absorbing
terminations and 12 episodes shorter than 16 transitions. Positions remained
within `[-4.049, 4.046]`, inside the declared observation bounds. Replay retained
short terminal episodes through its sequence-length buckets.

The ordinary continuation loss largely learned the majority class. A second,
bounded experiment set project-owned `world_model.continuation_terminal_weight`
to 100, weighting terminal terms in stock PyTorch BCE. This improved terminal
scores but changed calibration. An additional fixed set of 100 held-out seeds
`201000..201099`, with one context step, contained 44 terminal and 5,601
nonterminal forecast targets:

| Continuation Brier | Unweighted | Terminal weight 100 | Always continue |
| --- | ---: | ---: | ---: |
| Terminal targets | 0.985818 | 0.510244 | 1 |
| Nonterminal targets | 0.00000634 | 0.00640074 | 0 |
| All targets | 0.007690 | 0.010328 | 0.007795 |

Lower Brier is better. The weighted model did not beat always-continue overall;
the untrained model's terminal-only Brier was 0.223924. These results qualify
training and measurement of both classes, **not reliable termination prediction
or calibrated survival probabilities**. Observation/reward forecasting remained
better than persistence in the weighted run, but it used a different reset
distribution and must not be compared directly with the included model's table.
The separate reports remain under `build/learning/world-model-boundaries` and
`build/learning/world-model-boundaries-weighted` in the qualification workspace.
