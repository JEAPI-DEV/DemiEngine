# GPU foliage restart handoff — 2026-12-25

## State and priorities

- Base commit: `8a3a52b4`. Current tracked/untracked edits are unfinished WIP;
  preserve them. The user explicitly requested no reverts before pausing.
- Target: NVIDIA RTX 3070 Ti Laptop, Vulkan, Release, 2560×1440, toward 60 FPS.
- Prioritize frame-time p95/p99 and visible hitches over average/median FPS.
  Exclude initial loading and five seconds after the forest becomes ready.
- User reproduction: turn 180°, wait about five seconds, turn 180° again.
  The hitch recurs after a delay; continuous turning can feel smoother.
- Raw logs/CSV and temporary source snapshots previously stored in `/tmp`
  were lost at restart. Numbers below were preserved from conversation output,
  not recovered raw evidence. Rerun before making new performance claims.

## Work retained in the tree

- `FoliageVolumeRenderer3D`: cache static node bounds with instance poses;
  reject invisible roots before tier work; lazily refresh visited node and leaf
  tier decisions using serials. Precise per-tree tier decisions remain intact.
- `BgfxProfileCallback` / `BgfxGraphicsDevice`: transfer pipeline preparation
  lookup-to-write timings from the bgfx render thread to the frame profiler.
  These are diagnostic timings and can lag the API frame.
- Foliage runner: p95/p99/max, hitch counts, startup/steady split, retained-cache
  option, synchronized F10 start after warmup, turn-in-place route at 1.8 m eye
  height, per-turn/rest summaries. F10 must be sent with focused XTEST input and
  held briefly; targeted XSendEvent was not reliable with SDL keyboard state.
- Additional clipping/mirror/inside-volume GPU tests, independent stream tests,
  callback thread-transfer tests and Python measurement-window tests.
- Temporary duplicate-ray shader optimization was removed after no useful
  full-scene gain. Full-leaf bulk tier shortcut was also removed: its p95 was
  worse than the control despite far fewer CPU checks.
- Pinned bgfx sorts compute before graphics within each view even with
  sequential draw ordering. A manual compute/draw phase split was unnecessary
  and was removed. Do not repeat that refactor as a claimed optimization.

## Unfinished cache experiment — not a qualified fix

`TerrainGpuFieldCache3D` previously erased all undemanded entries each
presentation. Current WIP retains ready fields with live CPU sources/borrowers
and evicts unused, unborrowed fields under byte-budget pressure. Tests cover
revisit without reupload, LRU pressure, borrowed lifetime and source release.

The native retained-cache turn run failed after messages saying bgfx could not
create terrain normal/height textures and then render-target depth. The SDK's
texture handle pool defaults to 4096; handle exhaustion is suspected, not yet
confirmed with an allocation counter. Byte-budget checks alone are insufficient
if many tiny textures consume handles. Current `build/linux-release/demi`
contains this experiment. Do not call it stable or claim the hitch fixed.

Next: measure live texture/handle usage, bound retention against available
resources and/or share repeated per-field textures; rerun the paused-turn test.
Keep immutable borrowed GPU bindings and actual allocation accounting safe.
The material-array cache also drops untouched ready entries, but material upload
bytes were zero on the captured repeated hitches; it was not changed.

## Last recorded observations (raw traces lost)

| Test | p95 interval | p99 interval | Maximum |
| --- | ---: | ---: | ---: |
| Eager node/copy baseline, ~60.4 s steady orbit | 36.365 ms | 46.507 ms | 55.433 ms |
| Cached/lazy nodes, ~59.3 s steady orbit | 37.843 ms | 42.714 ms | 64.191 ms |
| FPS turn baseline, ~24.2 s, 360° in 2 s + 2 s pause | 29.16 ms | 35.56 ms | 234.9 ms |

Orbit CPU extraction fell 6.554 → 4.637 ms and shadow CPU 12.256 → 9.207 ms,
but p95 did not improve in that comparison. These orbit comparisons preceded
synchronized route starts, so they are not final qualified A/B results.

Turn maxima by pass were 234.9, 107.7, 107.9, 108.4, 108.1 and 109.3 ms.
Repeated stalls spent about 85 ms in `Backend.frame_advance_wait`; transform
preparations and far-record uploads stayed zero. Later pipeline preparation was
small and did not explain the repeating hitch. Terrain field uploads recurred;
one sampled hitch had 52,464 uploaded bytes while material-array uploads were
zero. Rare hitches can fall below the 1% cutoff, so retain max/hitch counts too.

Twelve focused Debug targets and four Release targets passed before the
retention experiment. Its updated cache unit test subsequently passed, but the
native allocation failure remains unresolved. Do not report a full green gate.

## Persistent evidence and reproduction

Recovery snapshot: `/home/jeapi/.local/state/demi-engine/benchmarks/20261225T114917Z-foliage-resume-9e055b38`. It contains the current diff, copies of changed
source/test files, provenance and the surviving baseline executable. It does
not contain recovered raw traces. Repository source/tests already survived.

Both flight runners now default to unique run folders under
`$XDG_STATE_HOME/demi-engine/benchmarks/` (normally `~/.local/state/...`).
Generated probes, effective project JSON, context and failure logs are retained;
only regenerable private project/user-state copies remain temporary.

Once the current experiment is safe to run, reproduce with:

```sh
VK_DRIVER_FILES=/usr/share/vulkan/icd.d/nvidia_icd.json DISPLAY=:0 \
python3 scripts/profile_foliage_orbit.py --route turn --width 2560 --height 1440 \
  --seconds 24 --turn-seconds 2 --turn-pause 5
```

This currently tests full 360° turns. Add a half-turn option to exactly match the
user's 180°/five-second reproduction. Do not omit vegetation or lower quality
when qualifying a final fix. Relaunch native processes after rebuilding.
