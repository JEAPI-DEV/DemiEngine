#!/usr/bin/env python3
"""Generate docs/subsystem-map.html from the source include graph.

The map is self-contained: all CSS, JavaScript and dependency data are embedded
in the generated HTML, so it can be opened directly from disk without a server
or network access.
"""

from __future__ import annotations

import collections
import datetime
import html
import json
import math
import os
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
SRC = ROOT / "src"
OUTPUT = ROOT / "docs" / "subsystem-map.html"

GROUPS: dict[str, dict[str, object]] = {
    "Tooling & Entry": {
        "color": "#a78bfa",
        "members": {"editor", "cli", "android", "runtime", "python", "learning"},
        "anchor": [-0.78, -0.1],
    },
    "App & Scripting": {
        "color": "#fb923c",
        "members": {"runtime/app", "runtime/scripting"},
        "anchor": [-0.38, -0.5],
    },
    "Presentation": {
        "color": "#f472b6",
        "members": {"runtime/render", "runtime/ui", "runtime/terrain"},
        "anchor": [0.05, -0.62],
    },
    "Gameplay Systems": {
        "color": "#4ade80",
        "members": {
            "runtime/physics",
            "runtime/destruction",
            "runtime/geometry",
            "runtime/animation",
            "runtime/camera",
            "runtime/visibility",
            "runtime/tilemap",
            "runtime/navigation",
            "runtime/isometric",
            "runtime/audio",
            "runtime/media",
            "runtime/network",
            "runtime/neural",
            "runtime/database",
            "runtime/data",
            "runtime/simulation",
        },
        "anchor": [0.7, 0.05],
    },
    "World & Assets": {
        "color": "#60a5fa",
        "members": {"runtime/scene", "runtime/assets", "assets"},
        "anchor": [-0.08, 0.2],
    },
    "Foundations & Platform": {
        "color": "#2dd4bf",
        "members": {
            "core",
            "diagnostics",
            "filesystem",
            "graph",
            "packages",
            "schema",
            "capabilities",
            "runtime/platform",
            "runtime/input",
            "runtime/concurrency",
            "runtime/profiling",
            "runtime/diagnostics",
            "runtime/debug",
        },
        "anchor": [-0.55, 0.62],
    },
}

DESCRIPTIONS: dict[str, str] = {
    "android": "Android application entry point. Hosts the runtime and bridges Android accessibility actions into the shared UI accessibility bridge.",
    "assets": "Authored asset contracts and offline pipeline: manifests/registry, importer registry, cook graph and cache, glTF model/LOD/material import, terrain payloads, fracture/masonry authoring, package content and render assets.",
    "capabilities": "Platform capability manifest shared by CLI doctor, editor and runtime feature gates.",
    "cli": "The `demi` and `demi-server` command front ends: project templates, validation, schema/HUD/scene/prefab/terrain/asset/package/cook/save/script/learn/Lua-stubs/test/build/run/doctor, plus Linux packaging and package content audit.",
    "core": "Engine identity/version constants and generated build version header.",
    "diagnostics": "Structured diagnostics used by assets, schema, CLI, editor and runtime loaders.",
    "editor": "Native ImGui docking editor (251 files): workspace documents, scene/HUD/terrain-asset sessions, reversible commands, hierarchy/inspector/assets/console/profiler panels, viewport and Game-view renderers, and embedded Play.",
    "filesystem": "Deterministic project discovery and paths, atomic text writes, and authored JSON patching.",
    "graph": "UI-free stable-ID dependency graph with topological ordering; used by terrain graphs and the asset cook graph.",
    "learning": "C++ episode environment and observation/action spaces for optional Python/Gymnasium training.",
    "packages": "Package manifests, lock files, hashing, resolution, archives, registry and installer.",
    "python": "Optional pybind11/Python module exposing the learning episode environment.",
    "runtime": "Minimal runtime executable entry point.",
    "runtime/animation": "Animation state machines, sprite animation, animation collision callbacks, procedural IK and model animation runtime.",
    "runtime/app": "Composition roots and host loops: `RuntimeApp` (headless, 2D and 3D loops), `EmbeddedRuntimeSession` (editor Play), bgfx 2D/3D app hosts, startup presentation, reload coordinator and 2D camera observation host.",
    "runtime/assets": "Runtime asset-group facade (`RuntimeAssetService`), startup bootstrap, watched reload, and loader adapters (headless, collider, terrain, renderer).",
    "runtime/audio": "Audio mixing and playback: `AudioSystem`, `AudioMixer`, `AudioSceneSystem`, miniaudio backend, clip preprocessing and asset loader.",
    "runtime/camera": "2D camera follow system, 3D camera math, and per-camera render scheduling.",
    "runtime/concurrency": "Worker pool `JobSystem`, completion primitive, async work queue/strand, and shared `AsyncResidency` cache admission.",
    "runtime/data": "Data asset store for JSON/YAML data assets consumed by Lua and runtime systems.",
    "runtime/database": "Database service and SQLite driver consumed by Lua and worker tasks.",
    "runtime/debug": "Debug overlay configuration and runtime debug snapshot types.",
    "runtime/destruction": "Destruction world coordinator: Blast fracture families, deferred visuals, checkpoints, impacts, cosmetic debris and detached fragment fades.",
    "runtime/diagnostics": "Runtime log buffer and device log writers.",
    "runtime/geometry": "3D mesh deformation, refinement and impact geometry helpers.",
    "runtime/input": "Input action parsing/resolution/rebinding, gameplay input service, touch gesture recognizer and input replay.",
    "runtime/isometric": "Isometric grid math, occupancy, placement rules, pathfinding, world queries and the Lua grid API.",
    "runtime/math": "Shared vector math used by camera, geometry, animation and render.",
    "runtime/media": "FFmpeg-backed video playback and frame texture exposure.",
    "runtime/navigation": "2D navigation grid used by Lua and debug rendering.",
    "runtime/network": "Networking stack: ENet transport, DTLS/TLS, game session authority, network contracts, ownership, replication, prediction, query history, HTTP and TCP clients.",
    "runtime/neural": "ONNX Runtime neural service, model asset loader, tensor/model implementation and tensor transfer.",
    "runtime/physics": "Box2D 2D simulation and Jolt 3D simulation with collider assets, spatial queries and contact phases.",
    "runtime/platform": "SDL3 platform host, window/input/clipboard, permissions, application services, directory/project watchers and managed processes.",
    "runtime/profiling": "Runtime profiler registry, frame timing, process resource sampling and profiler HUD layout.",
    "runtime/render": "Backend-neutral render interfaces plus bgfx implementations: `GpuResources`, `RenderCommands`, `GraphicsDevice`, `Canvas2D`, `FontAtlas2D`, `TextureLibrary2D`, `MaterialLibrary`, `BgfxRenderer2D`, `BgfxRenderer3D` and all bgfx3d passes (shadows, water, terrain patches, foliage volumes, post-process, particles, debug).",
    "runtime/scene": "Owns `World`, `EntityCollection` (EnTT component pools), component registry, scene/project/HUD parsers, `SceneFlow`, prefab service/cache, object model and command buffer, and transform hierarchies/snapshots.",
    "runtime/scripting": "Lua 5.4 + sol2 host: `LuaScriptHost`, ~40 binding modules, annotations, timers/events, scene flow API, save persistence, worker tasks, package test runner and E2E test runner.",
    "runtime/simulation": "Deterministic random-number state.",
    "runtime/terrain": "Terrain graph execution, generation pipeline, cook/storage, heightfield/LOD, regional streaming, scatter/vegetation, water systems and terrain rendering caches.",
    "runtime/tilemap": "Tilemap asset loading, runtime tile access/overrides, and generated Box2D collider construction from collision layers.",
    "runtime/ui": "HUD model and parser, layout engine, presentation cache, text shaping/rasterization, interaction/state/application controllers, events, tweens, virtual collections, localization and accessibility tree.",
    "runtime/visibility": "Fog-of-war geometry/discovery state and 2D visibility queries feeding the GPU fog renderer.",
    "schema": "Shared validation for project, scene, HUD, terrain, destruction, prefab placement and assets, plus schema export.",
}

HOT_NOTES: dict[str, str] = {
    "runtime/scene": "Structural hub: 26 groups include it; `World.h` is included by 70 files and pulls physics/UI/visibility/debug types into every consumer.",
    "runtime/scripting": "Coupling nexus: depends directly on 31 groups; `LuaScriptHost.h` is included by 47 files and owns or borrows ~20 services.",
    "runtime/render": "Measured 3D bottleneck: dense terrain captures show 23.61 ms CPU render preparation/submission vs 5.54 ms GPU; shadow cascades re-run world extraction per cascade.",
    "runtime/ui": "Measured 2D cost: HUD drawing + HUD-driven Lua updates are a large part of Dungeon's frame; runtime HUD grows from 206 authored nodes to 1,277 nodes.",
    "runtime/physics": "Tilemap A/B: 215 generated static colliders cost ~0.45 ms/fixed step before the static presentation-pose fix; Box2D solve itself is ~0.01 ms.",
    "runtime/terrain": "Largest runtime group (26,905 lines); terrain payload still carries a JSON-derived metadata section parsed at runtime.",
    "runtime/assets": "Loader adapters and asset-group facade; scene asset preparation drives renderer rebuilds.",
    "assets": "19 groups depend on it; one registry load hashes all locked package files.",
    "runtime/app": "Composition root with three loop bodies in `RuntimeApp.cpp` plus a fourth in `EmbeddedRuntimeSession.cpp`.",
    "editor": "Largest source group (41,766 lines / 251 files); each visible authored view owns its own BgfxRenderer3D/2D pair and asset registry.",
    "runtime/platform": "Input/event source for the whole runtime; SDL3 boundary.",
    "runtime/concurrency": "Multiple independent worker pools exist (render extraction, terrain, Lua workers, Jolt, asset decode, HTTP/TCP).",
    "runtime/profiling": "Global profiler registry is referenced by 12 groups; used for all measured scope timings.",
}


def classify(path: pathlib.Path) -> str:
    parts = path.relative_to(SRC).parts
    if len(parts) >= 3 and parts[0] == "demi" and parts[1] == "runtime":
        return "runtime/" + parts[2]
    if len(parts) >= 2:
        return parts[1] if parts[0] == "demi" else parts[0]
    return parts[0]


def group_of(subsystem: str) -> str:
    for group, info in GROUPS.items():
        if subsystem in info["members"]:
            return group
    return "Foundations & Platform"


def scan() -> dict:
    sources: dict[pathlib.Path, str] = {}
    stats: dict[str, dict[str, int]] = collections.defaultdict(
        lambda: {"files": 0, "lines": 0, "cpp": 0, "header": 0}
    )
    for dirpath, _, filenames in os.walk(SRC):
        for name in filenames:
            if not name.endswith((".cpp", ".h", ".hpp", ".cc")):
                continue
            path = pathlib.Path(dirpath) / name
            subsystem = classify(path)
            text = path.read_text(errors="ignore")
            sources[path] = text
            stats[subsystem]["files"] += 1
            stats[subsystem]["lines"] += text.count("\n") + (1 if text and not text.endswith("\n") else 0)
            if name.endswith((".cpp", ".cc")):
                stats[subsystem]["cpp"] += 1
            else:
                stats[subsystem]["header"] += 1

    include_re = re.compile(r'#\s*include\s*[<"]([^">]+)[">]')
    edge_counts: dict[tuple[str, str], int] = collections.Counter()
    edge_files: dict[tuple[str, str], set[str]] = collections.defaultdict(set)
    for path, text in sources.items():
        source_subsystem = classify(path)
        for match in include_re.finditer(text):
            inc = match.group(1)
            if not inc.startswith("demi/"):
                continue
            target = None
            for suffix in ("", ".h", ".hpp"):
                candidate = SRC / (inc + suffix)
                if candidate.exists():
                    target = candidate
                    break
            if target is None:
                continue
            target_subsystem = classify(target)
            if target_subsystem == source_subsystem:
                continue
            edge_counts[(source_subsystem, target_subsystem)] += 1
            edge_files[(source_subsystem, target_subsystem)].add(str(path.relative_to(ROOT)))

    subsystems = sorted(stats)
    deps: dict[str, list[dict]] = {s: [] for s in subsystems}
    dependents: dict[str, list[dict]] = {s: [] for s in subsystems}
    for (a, b), count in edge_counts.items():
        deps[a].append(
            {"id": b, "includes": count, "files": len(edge_files[(a, b)])}
        )
        dependents[b].append(
            {"id": a, "includes": count, "files": len(edge_files[(a, b)])}
        )
    for s in subsystems:
        deps[s].sort(key=lambda e: (-e["includes"], e["id"]))
        dependents[s].sort(key=lambda e: (-e["includes"], e["id"]))

    adjacency = {s: {e["id"] for e in deps[s]} for s in subsystems}
    index: dict[str, int] = {}
    low: dict[str, int] = {}
    stack: list[str] = []
    on_stack: set[str] = set()
    components: list[list[str]] = []
    counter = [0]

    def strong_connect(node: str) -> None:
        index[node] = low[node] = counter[0]
        counter[0] += 1
        stack.append(node)
        on_stack.add(node)
        for nxt in adjacency.get(node, ()):
            if nxt not in index:
                strong_connect(nxt)
                low[node] = min(low[node], low[nxt])
            elif nxt in on_stack:
                low[node] = min(low[node], index[nxt])
        if low[node] == index[node]:
            component = []
            while True:
                item = stack.pop()
                on_stack.remove(item)
                component.append(item)
                if item == node:
                    break
            components.append(component)

    for s in subsystems:
        if s not in index:
            strong_connect(s)
    sccs = sorted(
        [sorted(c) for c in components if len(c) > 1], key=lambda c: (-len(c), c)
    )
    cyclic = {s for component in sccs for s in component}

    top_level = {s for s in subsystems if not s.startswith("runtime/")}
    nodes = []
    for s in subsystems:
        info = stats[s]
        short = s[len("runtime/"):] if s.startswith("runtime/") else s
        if short in top_level and short != s:
            short = "rt/" + short
        fan_in = len(dependents[s])
        fan_out = len(deps[s])
        nodes.append(
            {
                "id": s,
                "short": short,
                "group": group_of(s),
                "files": info["files"],
                "lines": info["lines"],
                "cpp": info["cpp"],
                "headers": info["header"],
                "fanIn": fan_in,
                "fanOut": fan_out,
                "instability": round(fan_out / (fan_in + fan_out), 2)
                if fan_in + fan_out
                else 0.0,
                "cyclic": s in cyclic,
                "description": DESCRIPTIONS.get(
                    s, "Engine source group; see direct dependencies below."
                ),
                "hot": HOT_NOTES.get(s, ""),
                "deps": deps[s],
                "dependents": dependents[s],
            }
        )
    return {
        "subsystems": nodes,
        "sccs": sccs,
        "edgeCount": len(edge_counts),
        "includeEdges": sum(edge_counts.values()),
    }


def build_html(data: dict) -> str:
    generated = datetime.datetime.now().strftime("%Y-%m-%d %H:%M")
    data_json = json.dumps(data, ensure_ascii=False)
    payload = data_json.replace("</", "<\\/")
    return HTML_TEMPLATE.replace("__DATA__", payload).replace(
        "__GENERATED__", html.escape(generated)
    )


HTML_TEMPLATE = r"""<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>DemiEngine subsystem map</title>
<style>
:root {
  --bg: #0b1120;
  --panel: #111a2e;
  --panel-2: #17233c;
  --line: #263654;
  --text: #e6edf7;
  --muted: #93a4bf;
  --accent: #38bdf8;
  --good: #4ade80;
  --warn: #fbbf24;
  --hot: #fb7185;
  font-family: ui-sans-serif, system-ui, -apple-system, "Segoe UI", Roboto, sans-serif;
}
* { box-sizing: border-box; }
html, body { margin: 0; background: var(--bg); color: var(--text); }
body { line-height: 1.5; }
a { color: var(--accent); }
header {
  padding: 28px 36px 18px;
  border-bottom: 1px solid var(--line);
  background: linear-gradient(135deg, #0f172a 0%, #111a2e 55%, #15233d 100%);
}
header h1 { margin: 0 0 6px; font-size: 28px; letter-spacing: -.02em; }
header p { margin: 4px 0; color: var(--muted); max-width: 1100px; }
.badges { display: flex; flex-wrap: wrap; gap: 8px; margin-top: 14px; }
.badge {
  display: inline-flex; gap: 6px; align-items: center;
  padding: 4px 10px; border-radius: 999px;
  border: 1px solid var(--line); background: #0d1729; color: var(--muted);
  font-size: 12px; white-space: nowrap;
}
.badge strong { color: var(--text); font-weight: 600; }
main { padding: 22px 36px 48px; max-width: 1760px; margin: 0 auto; }
section { margin-bottom: 28px; }
h2 { font-size: 19px; margin: 0 0 12px; letter-spacing: -.01em; }
h3 { font-size: 15px; margin: 18px 0 8px; }
.card {
  background: var(--panel); border: 1px solid var(--line);
  border-radius: 12px; padding: 16px 18px;
}
.grid-2 { display: grid; grid-template-columns: minmax(0, 1.55fr) minmax(320px, .85fr); gap: 16px; }
@media (max-width: 1150px) { .grid-2 { grid-template-columns: 1fr; } }
.graph-shell { position: relative; min-height: 680px; padding: 0; overflow: hidden; }
#graph { width: 100%; height: 680px; display: block; cursor: grab; }
#graph.dragging { cursor: grabbing; }
.toolbar {
  display: flex; flex-wrap: wrap; gap: 8px; align-items: center;
  padding: 12px 14px; border-bottom: 1px solid var(--line);
  background: var(--panel-2); border-radius: 12px 12px 0 0;
}
.toolbar input[type=search] {
  background: #0c1526; color: var(--text); border: 1px solid var(--line);
  border-radius: 8px; padding: 6px 10px; min-width: 220px; font: inherit;
}
.toolbar button, .chip {
  background: #13203a; color: var(--text); border: 1px solid var(--line);
  padding: 6px 10px; border-radius: 8px; cursor: pointer; font: inherit; font-size: 13px;
}
.toolbar button.active { border-color: var(--accent); color: var(--accent); }
.toolbar button:hover, .chip:hover { border-color: var(--accent); }
.legend { display: flex; flex-wrap: wrap; gap: 10px; margin-left: auto; }
.legend span { display: inline-flex; align-items: center; gap: 6px; font-size: 12px; color: var(--muted); }
.dot { width: 10px; height: 10px; border-radius: 50%; display: inline-block; }
#tooltip {
  position: absolute; pointer-events: none; z-index: 5; display: none;
  background: #060c18; border: 1px solid #334a6e; border-radius: 8px;
  padding: 8px 10px; font-size: 12px; max-width: 320px; white-space: pre-line;
  box-shadow: 0 10px 30px rgba(0,0,0,.45);
}
aside.details { min-height: 300px; }
aside.details h3 { margin-top: 0; }
.muted { color: var(--muted); }
.small { font-size: 12px; }
.stat-grid { display: grid; grid-template-columns: repeat(2, minmax(0,1fr)); gap: 8px; margin: 12px 0; }
.stat { background: var(--panel-2); border: 1px solid var(--line); border-radius: 8px; padding: 8px 10px; }
.stat b { display: block; font-size: 18px; }
.stat span { font-size: 11px; color: var(--muted); text-transform: uppercase; letter-spacing: .06em; }
.dep-list { display: flex; flex-direction: column; gap: 4px; max-height: 230px; overflow: auto; padding-right: 4px; }
.dep-item {
  display: flex; justify-content: space-between; gap: 8px; align-items: center;
  background: #0f1a2e; border: 1px solid #1e304c; border-radius: 6px;
  padding: 4px 8px; cursor: pointer; font-size: 12px;
}
.dep-item:hover { border-color: var(--accent); }
.dep-item .count { color: var(--muted); white-space: nowrap; }
.hot-note {
  border-left: 3px solid var(--hot); background: rgba(251,113,133,.08);
  padding: 8px 10px; border-radius: 0 8px 8px 0; font-size: 13px; margin: 10px 0;
}
.cycle-note { border-left-color: var(--warn); background: rgba(251,191,36,.08); }
table { width: 100%; border-collapse: collapse; font-size: 13px; }
th, td { text-align: left; padding: 8px 10px; border-bottom: 1px solid var(--line); vertical-align: top; }
th { color: var(--muted); font-weight: 600; font-size: 11px; text-transform: uppercase; letter-spacing: .06em; }
tr:hover td { background: rgba(56,189,248,.04); }
td.num, th.num { text-align: right; font-variant-numeric: tabular-nums; white-space: nowrap; }
.pill {
  display: inline-block; padding: 1px 7px; border-radius: 999px;
  font-size: 11px; border: 1px solid var(--line); color: var(--muted);
  white-space: nowrap;
}
.pill.hot { color: var(--hot); border-color: rgba(251,113,133,.5); }
.pill.cyclic { color: var(--warn); border-color: rgba(251,191,36,.4); }
.table-wrap { max-height: 620px; overflow: auto; }
.pipeline { display: grid; grid-template-columns: repeat(auto-fit, minmax(250px, 1fr)); gap: 12px; }
.stage { background: var(--panel-2); border: 1px solid var(--line); border-radius: 10px; padding: 12px 14px; }
.stage h4 { margin: 0 0 8px; font-size: 14px; }
.stage ol { margin: 0; padding-left: 20px; font-size: 12.5px; color: #cbd5e1; }
.stage li { margin: 3px 0; }
.metric-good { color: var(--good); font-weight: 600; }
.metric-warn { color: var(--warn); font-weight: 600; }
code { background: #0b1424; border: 1px solid #1d2d48; border-radius: 4px; padding: 1px 5px; font-size: .9em; }
footer { color: var(--muted); font-size: 12px; border-top: 1px solid var(--line); padding-top: 14px; }
</style>
</head>
<body>
<header>
  <h1>DemiEngine — subsystem connection map</h1>
  <p>Every source-level engine subsystem (44 groups under <code>src/</code>), its direct C++ include dependencies,
     the reverse dependents, and the runtime data-flow pipelines. Nodes are clickable; edges are directed includes.</p>
  <div class="badges">
    <span class="badge">Groups <strong id="badge-groups"></strong></span>
    <span class="badge">Subsystem edges <strong id="badge-edges"></strong></span>
    <span class="badge">Include references <strong id="badge-includes"></strong></span>
    <span class="badge">Strongly connected component <strong id="badge-scc"></strong></span>
    <span class="badge">Generated <strong>__GENERATED__</strong></span>
  </div>
</header>
<main>
  <section>
    <div class="grid-2">
      <div class="card graph-shell">
        <div class="toolbar">
          <input id="search" type="search" placeholder="Search subsystem…" aria-label="Search subsystem">
          <button id="btn-all" class="active">All edges</button>
          <button id="btn-cycle">Cycles only</button>
          <button id="btn-hot">Hot only</button>
          <button id="btn-layout">Re-layout</button>
          <div class="legend" id="legend"></div>
        </div>
        <div id="tooltip"></div>
        <svg id="graph" role="img" aria-label="Directed include dependency graph of DemiEngine subsystems"></svg>
      </div>
      <aside class="card details" id="details">
        <h3>Select a subsystem</h3>
        <p class="muted">Click a node to inspect its dependencies, dependents, size and measured notes.
           Drag nodes to rearrange; scroll to zoom; drag the background to pan.</p>
        <h3>Matched Release measurements</h3>
        <table>
          <thead><tr><th>Workload / metric</th><th class="num">Before</th><th class="num">After</th><th class="num">Change</th></tr></thead>
          <tbody id="wins"></tbody>
        </table>
        <p class="small muted" id="wins-note"></p>
      </aside>
    </div>
  </section>

  <section class="card">
    <h2>Runtime pipelines (main thread order)</h2>
    <div class="pipeline">
      <div class="stage">
        <h4>Startup</h4>
        <ol>
          <li><code>loadAssetRegistry(projectDirectory)</code> (once, shared)</li>
          <li><code>loadProject</code> → project JSON → <code>buildSceneWorld</code></li>
          <li>prefab expansion → component parsing → terrain materialization → HUD load</li>
          <li>audio / media / network services, <code>RuntimeAssetService::configure</code></li>
          <li><code>RuntimePrefabService</code> + initial terrain scatter</li>
          <li><code>LuaScriptHost::initialize</code> → <code>loadWorldScripts</code></li>
          <li><code>Bgfx2DAppHost</code> or <code>Bgfx3DAppHost</code> initialize</li>
          <li><code>prepareInitialSceneAssets</code> → <code>luaHost.start()</code> → loop</li>
        </ol>
      </div>
      <div class="stage">
        <h4>Fixed step (while accumulator ≥ fixedStep)</h4>
        <ol>
          <li><code>Lua.fixed_update</code> → <code>on_fixed_update</code> per script</li>
          <li><code>RegionalTerrainSystem::update</code></li>
          <li><code>synchronizeTerrainVisibility</code></li>
          <li><code>Physics2D.step</code> → sync bodies, Box2D Step, contacts, writeback</li>
          <li><code>Physics3D.step</code> → transform snapshot, Jolt, destruction, characters, contacts</li>
          <li><code>luaHost.advanceFixedTime</code></li>
        </ol>
      </div>
      <div class="stage">
        <h4>Variable update</h4>
        <ol>
          <li><code>Network.update</code></li>
          <li>Animation state machine / sprite animation / animation collision</li>
          <li><code>Lua.update</code>: asset updates, hot reload, worker main calls,
              animation/physics/HUD events, timers, <code>on_update</code> per script, <code>flushWorldCommands</code></li>
          <li>UI tweens + <code>UiLayoutEngine::ensure</code></li>
          <li><code>Camera2D.update</code>, tilemap collision rebuild, pending scene load</li>
          <li><code>Audio.update</code> → <code>Media.update</code> → accessibility update</li>
        </ol>
      </div>
      <div class="stage">
        <h4>2D render</h4>
        <ol>
          <li><code>Bgfx2DAppHost::renderFrame</code> → <code>BgfxRenderer2D::beginFrame</code></li>
          <li><code>drawWorld</code>: tilemap → iso → colliders → sprites → particles → fog → debug</li>
          <li><code>drawHud</code> → <code>UiCanvasRenderer::draw</code>: layout ensure, presentation cache,
              text layout cache, canvas quads</li>
          <li><code>endFrame</code> → <code>Canvas2D::flush</code> → <code>RenderCommands</code> → bgfx</li>
        </ol>
      </div>
      <div class="stage">
        <h4>3D render</h4>
        <ol>
          <li><code>Bgfx3DAppHost::renderFrames</code> → <code>BgfxRenderer3D::renderFrame</code></li>
          <li>collect lighting → configure terrain presentation → foliage begin</li>
          <li>directional shadows: one <code>renderView</code> per cascade (up to 4)</li>
          <li>optional water capture / opaque depth view</li>
          <li>main <code>renderView</code>: terrain extraction → visibility extraction → terrain/animated prep →
              order → sky/lights → terrain flush → submit meshes → water/transparent → debris → particles →
              debug → overlay HUD/UI → post-process</li>
          <li><code>context_.endFrame()</code> → <code>bgfx::frame()</code></li>
        </ol>
      </div>
      <div class="stage">
        <h4>Editor</h4>
        <ol>
          <li><code>EditorWorkspace</code> document sessions (Scene / Prefab / HUD / Terrain asset)</li>
          <li><code>EditorShell::draw</code> (ImGui panels, docking, inspector, console)</li>
          <li><code>EditorPlaySession</code> → <code>EmbeddedRuntimeSession::advance</code></li>
          <li><code>EditorGameRenderer</code> → BgfxRenderer2D/3D into Game target</li>
          <li><code>EditorViewportRenderer</code> per visible authored view (2D/3D/HUD)</li>
          <li><code>EditorUiHost::endFrame</code> → bgfx present</li>
        </ol>
      </div>
    </div>
  </section>

  <section class="card" id="moving-camera">
    <h2>Moving-camera 2560×1440 validation</h2>
    <p class="muted small" id="moving-note"></p>
    <table>
      <thead><tr><th>Metric</th><th>Result</th></tr></thead>
      <tbody id="moving-rows"></tbody>
    </table>
  </section>

  <section class="card">
    <h2>Every subsystem</h2>
    <p class="muted small">Fan-in = number of source groups that include this group.
       Fan-out = number of groups this group includes. Instability = fan-out / (fan-in + fan-out).</p>
    <div class="table-wrap">
      <table id="subsystem-table">
        <thead>
          <tr>
            <th>Subsystem</th><th>Group</th><th class="num">Files</th><th class="num">Lines</th>
            <th class="num">Fan-in</th><th class="num">Fan-out</th><th class="num">Instability</th>
            <th>Depends on</th><th>Role / measured note</th>
          </tr>
        </thead>
        <tbody></tbody>
      </table>
    </div>
  </section>

  <section class="card">
    <h2>Cyclic SCCs (direct include cycles > 1 group)</h2>
    <div id="sccs" class="small"></div>
  </section>

  <footer>
    Generated by <code>scripts/generate_subsystem_map.py</code> from <code>src/</code> include directives.
    Measurements come from the final matched captures in this repository's documentation and local qualification runs.
  </footer>
</main>
<script>
const DATA = __DATA__;
const GROUP_COLORS = {};
DATA.groups.forEach(g => GROUP_COLORS[g.name] = g.color);

const svg = document.getElementById('graph');
svg.setAttribute('viewBox', '0 0 1000 640');
const tooltip = document.getElementById('tooltip');
const details = document.getElementById('details');
const nodes = DATA.subsystems.map((s, i) => Object.assign({}, s, {index: i, x: 0, y: 0, vx: 0, vy: 0}));
const byId = new Map(nodes.map(n => [n.id, n]));
const edges = [];
for (const node of nodes) {
  for (const dep of node.deps) {
    if (byId.has(dep.id)) edges.push({source: node, target: byId.get(dep.id), includes: dep.includes, files: dep.files});
  }
}

document.getElementById('badge-groups').textContent = nodes.length;
document.getElementById('badge-edges').textContent = DATA.edgeCount;
document.getElementById('badge-includes').textContent = DATA.includeEdges.toLocaleString();
document.getElementById('badge-scc').textContent = DATA.sccs[0] ? DATA.sccs[0].length + ' groups' : 'none';

const legend = document.getElementById('legend');
for (const g of DATA.groups) {
  const span = document.createElement('span');
  span.innerHTML = '<i class="dot" style="background:' + g.color + '"></i>' + g.name;
  legend.appendChild(span);
}

const W = 1200, H = 680;
let viewTransform = {x: 500, y: 320, k: 1};
const world = document.createElementNS('http://www.w3.org/2000/svg', 'g');
world.setAttribute('id', 'world');
svg.appendChild(world);
const edgeLayer = document.createElementNS('http://www.w3.org/2000/svg', 'g');
const nodeLayer = document.createElementNS('http://www.w3.org/2000/svg', 'g');
world.appendChild(edgeLayer);
world.appendChild(nodeLayer);

const svgNS = 'http://www.w3.org/2000/svg';
function el(name, attrs = {}) {
  const node = document.createElementNS(svgNS, name);
  for (const [k, v] of Object.entries(attrs)) node.setAttribute(k, v);
  return node;
}
function truncate(value, max) {
  return value.length > max ? value.slice(0, max - 1) + '…' : value;
}

const anchors = {};
for (const g of DATA.groups) anchors[g.name] = g.anchor;
let seed = 1337;
function rand() {
  seed = (seed * 1664525 + 1013904223) >>> 0;
  return seed / 4294967296;
}
function radius(node) {
  return Math.max(7, Math.min(25, 6.5 + Math.sqrt(node.lines) / 9));
}

function layout(iterations = 460) {
  seed = 1337;
  for (const node of nodes) {
    const a = anchors[node.group] || [0, 0];
    node.x = a[0] * 470 + (rand() - 0.5) * 190;
    node.y = a[1] * 290 + (rand() - 0.5) * 130;
    node.vx = 0; node.vy = 0;
  }
  const edgeWeight = e => 0.7 + Math.log10(e.includes + 1) * 0.55;
  for (let step = 0; step < iterations; step++) {
    const cooling = 1 - step / (iterations * 1.15);
    for (const node of nodes) { node.vx *= 0.74; node.vy *= 0.74; }
    for (let i = 0; i < nodes.length; i++) {
      for (let j = i + 1; j < nodes.length; j++) {
        const a = nodes[i], b = nodes[j];
        let dx = b.x - a.x, dy = b.y - a.y;
        let d2 = dx * dx + dy * dy;
        if (d2 < 1) { dx = (rand() - 0.5); dy = (rand() - 0.5); d2 = 1; }
        const d = Math.sqrt(d2);
        const min = radius(a) + radius(b) + 52;
        let force = 16000 / (d2 + 220);
        if (d < min) force += (min - d) * 0.65;
        const fx = dx / d * force, fy = dy / d * force;
        a.vx -= fx; a.vy -= fy;
        b.vx += fx; b.vy += fy;
      }
    }
    for (const e of edges) {
      const dx = e.target.x - e.source.x, dy = e.target.y - e.source.y;
      const d = Math.max(1, Math.hypot(dx, dy));
      const desired = 118;
      const force = (d - desired) * 0.0017 * edgeWeight(e);
      const fx = dx / d * force, fy = dy / d * force;
      e.source.vx += fx; e.source.vy += fy;
      e.target.vx -= fx; e.target.vy -= fy;
    }
    for (const node of nodes) {
      const a = anchors[node.group] || [0, 0];
      const ax = a[0] * 470, ay = a[1] * 290;
      node.vx += (ax - node.x) * 0.0018;
      node.vy += (ay - node.y) * 0.0018;
      node.vx += -node.x * 0.0005;
      node.vy += -node.y * 0.0005;
      node.x += node.vx * cooling;
      node.y += node.vy * cooling;
    }
  }
}

let selected = null;
let hovered = null;
let mode = 'all';
let query = '';
const edgeEls = new Map();
const nodeEls = new Map();
let nodeLabelEls = new Map();

function edgeKey(e) { return e.source.id + '\u0000' + e.target.id; }

function createElements() {
  edgeLayer.innerHTML = '';
  nodeLayer.innerHTML = '';
  edgeEls.clear(); nodeEls.clear(); nodeLabelEls.clear();
  for (const e of edges) {
    const path = el('path', {
      fill: 'none', stroke: '#64748b', 'stroke-width': 1,
      'stroke-opacity': 0.13, 'marker-end': 'url(#arrow)',
    });
    path.addEventListener('mouseenter', ev => {
      if (hovered === null) showTooltip(ev, e.source.id + ' → ' + e.target.id + '\n' + e.includes + ' includes in ' + e.files + ' files');
    });
    edgeLayer.appendChild(path);
    edgeEls.set(edgeKey(e), path);
  }
  for (const node of nodes) {
    const g = el('g', {style: 'cursor:pointer'});
    const halo = el('circle', {
      r: radius(node) + 5, fill: GROUP_COLORS[node.group] || '#94a3b8',
      'fill-opacity': 0, stroke: GROUP_COLORS[node.group] || '#94a3b8', 'stroke-width': 0,
    });
    const circle = el('circle', {
      r: radius(node), fill: GROUP_COLORS[node.group] || '#94a3b8',
      stroke: node.hot ? '#fb7185' : '#0b1120', 'stroke-width': node.hot ? 3 : 1.5,
    });
    const label = el('text', {
      y: radius(node) + 13, 'text-anchor': 'middle', fill: '#dbe7f8',
      'font-size': 11, 'font-weight': 500,
      style: 'pointer-events:none; paint-order: stroke; stroke:#0b1120; stroke-width:3px; stroke-linejoin:round',
    });
    label.textContent = node.short;
    g.appendChild(halo); g.appendChild(circle); g.appendChild(label);
    g.addEventListener('mouseenter', ev => {
      hovered = node.id;
      showTooltip(ev, node.id + '\n' + node.group + ' · ' + node.lines.toLocaleString() + ' lines in ' + node.files + ' files\nfan-in ' + node.fanIn + ' · fan-out ' + node.fanOut + (node.hot ? '\n' + truncate(node.hot, 160) : ''));
      updateHighlight();
    });
    g.addEventListener('mousemove', ev => moveTooltip(ev));
    g.addEventListener('mouseleave', () => { hovered = null; hideTooltip(); updateHighlight(); });
    g.addEventListener('click', ev => { ev.stopPropagation(); selectNode(node.id); });
    g.addEventListener('mousedown', ev => {
      ev.stopPropagation();
      const p = svgPoint(ev);
      dragging = {node, startX: p.x, startY: p.y, moved: false};
    });
    nodeLayer.appendChild(g);
    nodeEls.set(node.id, {g, circle, halo, label});
    nodeLabelEls.set(node.id, label);
  }
}

function applyPositions() {
  world.setAttribute('transform', `translate(${viewTransform.x} ${viewTransform.y}) scale(${viewTransform.k})`);
  for (const e of edges) {
    const a = e.source, b = e.target;
    const path = edgeEls.get(edgeKey(e));
    if (!path) continue;
    const r = radius(a);
    const dx = b.x - a.x, dy = b.y - a.y;
    const d = Math.max(1, Math.hypot(dx, dy));
    const sx = a.x + dx / d * r, sy = a.y + dy / d * r;
    const tr = radius(b);
    const tx = b.x - dx / d * (tr + 7), ty = b.y - dy / d * (tr + 7);
    const mx = (sx + tx) / 2 - dy * 0.08, my = (sy + ty) / 2 + dx * 0.08;
    path.setAttribute('d', `M ${sx.toFixed(1)} ${sy.toFixed(1)} Q ${mx.toFixed(1)} ${my.toFixed(1)} ${tx.toFixed(1)} ${ty.toFixed(1)}`);
  }
  for (const node of nodes) {
    const parts = nodeEls.get(node.id);
    if (!parts) continue;
    parts.g.setAttribute('transform', `translate(${node.x.toFixed(1)} ${node.y.toFixed(1)})`);
  }
}

function matchesQuery(node) {
  if (!query) return true;
  const q = query.toLowerCase();
  return node.id.toLowerCase().includes(q) || node.group.toLowerCase().includes(q) ||
         node.description.toLowerCase().includes(q);
}

function updateHighlight() {
  const focus = hovered || selected;
  document.querySelectorAll('#subsystem-table tbody tr').forEach(row => {
    row.style.display = matchesQuery(byId.get(row.dataset.id)) ? '' : 'none';
  });
  for (const node of nodes) {
    const parts = nodeEls.get(node.id);
    if (!parts) continue;
    const qMatch = matchesQuery(node);
    let visible = true;
    if (mode === 'cycle') visible = node.cyclic;
    if (mode === 'hot') visible = Boolean(node.hot);
    const linked = !focus || node.id === focus ||
      edges.some(e => (e.source.id === focus && e.target.id === node.id) ||
                       (e.target.id === focus && e.source.id === node.id));
    parts.g.style.opacity = (!qMatch || !visible) ? 0.08 : (linked ? 1 : 0.22);
    parts.halo.setAttribute('fill-opacity', node.id === selected ? 0.22 : (node.id === focus ? 0.14 : 0));
    parts.halo.setAttribute('stroke-width', node.id === focus ? 2 : 0);
    parts.circle.setAttribute('stroke', node.id === selected ? '#38bdf8' : (node.hot ? '#fb7185' : '#0b1120'));
    parts.circle.setAttribute('stroke-width', node.id === selected ? 3.5 : (node.hot ? 3 : 1.5));
  }
  for (const e of edges) {
    const path = edgeEls.get(edgeKey(e));
    if (!path) continue;
    const active = focus && (e.source.id === focus || e.target.id === focus);
    const qMatch = matchesQuery(e.source) && matchesQuery(e.target);
    let visible = true;
    if (mode === 'cycle') visible = e.source.cyclic && e.target.cyclic;
    if (mode === 'hot') visible = Boolean(e.source.hot) && Boolean(e.target.hot);
    if (!qMatch || !visible) {
      path.setAttribute('stroke-opacity', 0.02);
      path.setAttribute('stroke-width', 0.6);
      continue;
    }
    path.setAttribute('stroke-opacity', active ? 0.9 : (focus ? 0.03 : 0.12));
    path.setAttribute('stroke-width', active ? 1.6 + Math.log10(e.includes + 1) * 1.2 : 0.8 + Math.log10(e.includes + 1) * 0.35);
    path.setAttribute('stroke', active ? (e.source.id === focus ? '#38bdf8' : '#a78bfa') : '#64748b');
    if (active) edgeLayer.appendChild(path);
  }
}

function selectNode(id) {
  selected = id;
  const node = byId.get(id);
  details.innerHTML = '';
  const h = document.createElement('h3'); h.textContent = node.id; details.appendChild(h);
  const meta = document.createElement('p');
  meta.className = 'muted small';
  meta.textContent = node.group + (node.cyclic ? ' · in include cycle' : '');
  details.appendChild(meta);
  const desc = document.createElement('p'); desc.textContent = node.description; details.appendChild(desc);
  if (node.hot) {
    const note = document.createElement('div');
    note.className = 'hot-note' + (node.cyclic ? ' cycle-note' : '');
    note.textContent = node.hot;
    details.appendChild(note);
  }
  const grid = document.createElement('div'); grid.className = 'stat-grid';
  const stats = [
    ['Files', node.files], ['Lines', node.lines.toLocaleString()],
    ['Fan-in', node.fanIn], ['Fan-out', node.fanOut],
    ['Instability', node.instability.toFixed(2)], ['Includes from deps', node.deps.reduce((a, d) => a + d.includes, 0)],
  ];
  for (const [label, value] of stats) {
    const div = document.createElement('div'); div.className = 'stat';
    div.innerHTML = '<b>' + value + '</b><span>' + label + '</span>';
    grid.appendChild(div);
  }
  details.appendChild(grid);
  const addList = (title, items, reverse) => {
    const h4 = document.createElement('h3'); h4.textContent = title; details.appendChild(h4);
    if (!items.length) { const p = document.createElement('p'); p.className = 'muted small'; p.textContent = 'None'; details.appendChild(p); return; }
    const list = document.createElement('div'); list.className = 'dep-list';
    for (const item of items) {
      const row = document.createElement('div'); row.className = 'dep-item';
      const name = document.createElement('span'); name.textContent = item.id; row.appendChild(name);
      const count = document.createElement('span'); count.className = 'count'; count.textContent = item.includes + ' includes · ' + item.files + ' files'; row.appendChild(count);
      row.addEventListener('click', () => selectNode(item.id));
      list.appendChild(row);
    }
    details.appendChild(list);
  };
  addList('Depends on (' + node.deps.length + ')', node.deps, false);
  addList('Used by (' + node.dependents.length + ')', node.dependents, true);
  const clear = document.createElement('button');
  clear.className = 'chip';
  clear.textContent = 'Clear selection';
  clear.style.marginTop = '12px';
  clear.addEventListener('click', clearSelection);
  details.appendChild(clear);
  updateHighlight();
  renderTable();
}

let initialDetailsMarkup = '';
function clearSelection() {
  selected = null;
  details.innerHTML = initialDetailsMarkup;
  updateHighlight();
  renderTable();
}

function showTooltip(ev, text) {
  tooltip.textContent = text;
  tooltip.style.display = 'block';
  moveTooltip(ev);
}
function moveTooltip(ev) {
  const rect = svg.getBoundingClientRect();
  let x = ev.clientX - rect.left + 14, y = ev.clientY - rect.top + 14;
  x = Math.min(x, rect.width - 320);
  tooltip.style.left = x + 'px';
  tooltip.style.top = y + 'px';
}
function hideTooltip() { tooltip.style.display = 'none'; }

function renderTable() {
  const tbody = document.querySelector('#subsystem-table tbody');
  if (tbody.dataset.built !== '1') {
    tbody.innerHTML = '';
    for (const node of nodes) {
      const tr = document.createElement('tr');
      tr.dataset.id = node.id;
      const deps = node.deps.slice(0, 6).map(d => d.id + ' (' + d.includes + ')').join(', ') +
        (node.deps.length > 6 ? ', +' + (node.deps.length - 6) + ' more' : '');
      tr.innerHTML =
        '<td><strong>' + node.id + '</strong>' + (node.cyclic ? ' <span class="pill cyclic">cycle</span>' : '') + (node.hot ? ' <span class="pill hot">hot</span>' : '') + '</td>' +
        '<td><span class="pill"><i class="dot" style="background:' + (GROUP_COLORS[node.group] || '#94a3b8') + '"></i> ' + node.group + '</span></td>' +
        '<td class="num">' + node.files + '</td>' +
        '<td class="num">' + node.lines.toLocaleString() + '</td>' +
        '<td class="num">' + node.fanIn + '</td>' +
        '<td class="num">' + node.fanOut + '</td>' +
        '<td class="num">' + node.instability.toFixed(2) + '</td>' +
        '<td class="small">' + (deps ? deps : '<span class="muted">none</span>') + '</td>' +
        '<td class="small">' + node.description + (node.hot ? '<br><span style="color:#fb7185">' + node.hot + '</span>' : '') + '</td>';
      tr.addEventListener('click', () => selectNode(node.id));
      tbody.appendChild(tr);
    }
    tbody.dataset.built = '1';
  }
  for (const tr of tbody.querySelectorAll('tr')) {
    tr.style.display = matchesQuery(byId.get(tr.dataset.id)) ? '' : 'none';
  }
}

function svgPoint(ev) {
  const pt = svg.createSVGPoint();
  pt.x = ev.clientX; pt.y = ev.clientY;
  const matrix = svg.getScreenCTM();
  if (!matrix) return {x: ev.clientX, y: ev.clientY};
  const p = pt.matrixTransform(matrix.inverse());
  return {x: p.x, y: p.y};
}
let dragging = null;
let panning = null;
svg.addEventListener('mousedown', ev => {
  if (ev.target === svg) {
    const p = svgPoint(ev);
    panning = {x: p.x, y: p.y, tx: viewTransform.x, ty: viewTransform.y};
  }
});
window.addEventListener('mousemove', ev => {
  const p = svgPoint(ev);
  if (dragging) {
    const dx = (p.x - dragging.startX) / viewTransform.k;
    const dy = (p.y - dragging.startY) / viewTransform.k;
    dragging.node.x += dx; dragging.node.y += dy;
    dragging.startX = p.x; dragging.startY = p.y;
    dragging.moved = true;
    applyPositions();
  } else if (panning) {
    viewTransform.x = panning.tx + (p.x - panning.x);
    viewTransform.y = panning.ty + (p.y - panning.y);
    applyPositions();
  }
});
window.addEventListener('mouseup', () => { dragging = null; panning = null; });
svg.addEventListener('wheel', ev => {
  ev.preventDefault();
  const p = svgPoint(ev);
  const factor = ev.deltaY < 0 ? 1.12 : 1 / 1.12;
  const newK = Math.max(0.35, Math.min(3.2, viewTransform.k * factor));
  viewTransform.x = p.x - (p.x - viewTransform.x) * (newK / viewTransform.k);
  viewTransform.y = p.y - (p.y - viewTransform.y) * (newK / viewTransform.k);
  viewTransform.k = newK;
  applyPositions();
}, {passive: false});

document.getElementById('search').addEventListener('input', ev => {
  query = ev.target.value;
  updateHighlight();
});
const modeButtons = {
  all: document.getElementById('btn-all'),
  cycle: document.getElementById('btn-cycle'),
  hot: document.getElementById('btn-hot'),
};
for (const [name, button] of Object.entries(modeButtons)) {
  button.addEventListener('click', () => {
    mode = name;
    for (const [otherName, other] of Object.entries(modeButtons)) other.classList.toggle('active', otherName === name);
    updateHighlight();
  });
}
document.getElementById('btn-layout').addEventListener('click', () => {
  layout();
  applyPositions();
  updateHighlight();
});

document.getElementById('wins').innerHTML = DATA.performance.rows.map(r =>
  '<tr><td>' + r.label + '</td><td class="num">' + r.before + '</td><td class="num">' + r.after + '</td><td class="num metric-good">' + r.change + '</td></tr>'
).join('');
document.getElementById('wins-note').textContent = DATA.performance.note;
initialDetailsMarkup = details.innerHTML;

document.getElementById('moving-note').textContent = DATA.moving.note;
document.getElementById('moving-rows').innerHTML = DATA.moving.metrics.map(row =>
  '<tr><td>' + row.label + '</td><td class="num">' + row.value + '</td></tr>'
).join('');

const sccs = document.getElementById('sccs');
if (DATA.sccs.length === 0) sccs.textContent = 'No multi-group cycles.';
for (const component of DATA.sccs) {
  const p = document.createElement('p');
  p.innerHTML = '<strong>' + component.length + ' groups:</strong> ' +
    component.map(x => '<code>' + x + '</code>').join(' ');
  sccs.appendChild(p);
}

// Arrow marker
const defs = el('defs');
defs.innerHTML = '<marker id="arrow" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="5" markerHeight="5" orient="auto-start-reverse"><path d="M 0 0 L 10 5 L 0 10 z" fill="#64748b"></path></marker>';
svg.appendChild(defs);
svg.insertBefore(defs, world);

layout();
createElements();
applyPositions();
renderTable();
updateHighlight();
</script>
</body>
</html>
"""


def main() -> int:
    data = scan()
    data["groups"] = [
        {"name": name, "color": info["color"], "anchor": info["anchor"]}
        for name, info in GROUPS.items()
    ]
    data["performance"] = {
        "note": "Matched Release captures (600 frames, warm frames 60-599, same machine, "
                "Xvfb/Vulkan, one instance at a time). Dungeon bench copy only disables the "
                "unused stairs transition so captures stay on floor 1. Absolute GPU times from "
                "software Vulkan are not hardware-limit claims. Lua.update stayed within "
                "noise (+0.10 ms); the remaining frame cost is simulation + presentation pacing.",
        "rows": [
            {"label": "Dungeon 2D — frame total median", "before": "4.125 ms", "after": "1.791 ms", "change": "−57%"},
            {"label": "Dungeon 2D — frame total p95", "before": "4.801 ms", "after": "2.201 ms", "change": "−54%"},
            {"label": "Dungeon 2D — render prep median", "before": "2.281 ms", "after": "0.200 ms", "change": "−91%"},
            {"label": "Dungeon 2D — update median", "before": "1.773 ms", "after": "1.540 ms", "change": "−13%"},
            {"label": "Dungeon 2D — Physics2D.step median", "before": "0.592 ms", "after": "0.432 ms", "change": "−27%"},
            {"label": "Dungeon 2D — Lua.update median", "before": "0.638 ms", "after": "0.737 ms", "change": "+15% (noise)"},
            {"label": "Dungeon 2D — process CPU median", "before": "30.7 %", "after": "16.4 %", "change": "−47%"},
            {"label": "minimal_3d — render prep median", "before": "0.546 ms", "after": "0.233 ms", "change": "−57%"},
            {"label": "minimal_3d — frame total median", "before": "6.475 ms", "after": "6.479 ms", "change": "unchanged (present/vsync bound)"},
            {"label": "terrain_3d — startup wall time", "before": "5.903 s", "after": "5.018 s", "change": "−15%"},
            {"label": "terrain_3d — Prefab.prepare_instance (3 calls)", "before": "764.5 ms", "after": "248.9 ms", "change": "−67%"},
            {"label": "terrain_3d — Asset.registry_load (one call)", "before": "173.2 ms", "after": "173.3 ms", "change": "unchanged per call; 2-3 extra calls removed"},
        ],
    }
    data["moving"] = {
        "note": "2560x1440 moving orbit on the RTX 3070 Ti Laptop GPU (XWayland, Vulkan, "
                "Linux Release): camera orbits 400 m at 35 m above raycast green rolling Alpine "
                "hills while rotating toward the center. Final scene uses Poly Haven Tree Small 02 "
                "and Island Tree 02 plus understory. Software-Vulkan control measured 5.95 FPS "
                "(llvmpipe); the RTX result is 19.11 FPS median (52.34 ms). Remaining hardware "
                "limits are CPU render preparation (43.3 ms: 5 render views, per-tree instance "
                "preparation) plus 24.0 ms GPU time.",
        "metrics": [
            {"label": "Viewport / GPU", "value": "2560 x 1440 / NVIDIA RTX 3070 Ti Laptop (0x10de/0x24a0)"},
            {"label": "Frames / moving / foliage-active moving", "value": "839 / 544 / 539"},
            {"label": "FPS median / p5 / min with forest", "value": "19.11 / 15.82 / 4.49"},
            {"label": "FPS range across final RTX captures (median)", "value": "18.59 - 20.52"},
            {"label": "Frame interval median / p95", "value": "52.34 / 63.19 ms"},
            {"label": "Frame.total median / p95", "value": "51.16 / 62.05 ms"},
            {"label": "Frame.update median", "value": "7.30 ms"},
            {"label": "Render.total median", "value": "43.50 ms"},
            {"label": "Render.prepare_cpu median", "value": "43.33 ms"},
            {"label": "Graphics.gpu median / p95", "value": "23.98 / 29.45 ms"},
            {"label": "GPU main view median / p95", "value": "19.82 / 22.91 ms"},
            {"label": "Renderer3D.extract_view median (5 views)", "value": "17.88 ms"},
            {"label": "Renderer3D.directional_shadow median", "value": "19.00 ms"},
            {"label": "Renderer3D.submit_meshes median", "value": "12.59 ms"},
            {"label": "Renderer3D.foliage.prepare median / p95", "value": "0.08 / 0.31 ms"},
            {"label": "Scene triangles / shadow triangles (median)", "value": "4.89M / 6.45M"},
            {"label": "Scene batches / shadow batches (median)", "value": "431 / 501"},
            {"label": "Foliage ready sources (max)", "value": "109"},
            {"label": "Foliage total tiles (max)", "value": "23,075"},
            {"label": "Selected mid VoxelTiles / represented instances (max)", "value": "29,169 / 29,169"},
            {"label": "Selected far AggregateTiles (max)", "value": "0 (400 m orbit stays in mid-tier range)"},
            {"label": "GPU atlas / charged resident bytes (max)", "value": "16 MiB / 105.8 MiB"},
            {"label": "Admission budget / tile budget misses", "value": "22.91 GiB / 0"},
            {"label": "Scene asset change", "value": "Poly Haven Tree Small 02 + Island Tree 02 green leaf maps, re-baked green impostor atlas, green rolling-hill terrain, denser grass and understory (wildflowers, shrubs, sorrel)"},
            {"label": "Software-Vulkan 1440p control", "value": "5.95 FPS median, 167.99 ms frame interval"},
        ],
    }
    OUTPUT.write_text(build_html(data), encoding="utf-8")
    print(f"Wrote {OUTPUT} ({OUTPUT.stat().st_size} bytes): "
          f"{len(data['subsystems'])} subsystems, {data['edgeCount']} edges, "
          f"{data['includeEdges']} include references")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
