#!/usr/bin/env python3
"""Run the Alpine foliage probe at a fixed native render size in a private copy.

Compare --voxels off and on with the same Release binary, resolution and route.
Captures only the launched runtime window. Leaves project sources/user state alone.
"""
import argparse
import csv
import json
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time


def summarize(path):
    frames = {}
    with path.open() as source:
        for row in csv.DictReader(source):
            name = row['scope']
            relevant = name.startswith(('Bench.flight.', 'Renderer3D.foliage.',
                                       'Renderer3D.view.')) or name in (
                'Frame.total', 'Frame.interval', 'Window.refresh_hz', 'Frame.update', 'Render.total', 'Graphics.gpu',
                'Renderer3D.viewport_width', 'Renderer3D.viewport_height',
                'Renderer3D.triangles', 'Terrain.region.vegetation_cells')
            if relevant:
                frames.setdefault(int(row['frame']), {})[name] = float(
                    row['gauge'] or row['total_ms'])
    result = {}
    for phase in ('opening', 'outbound', 'settled', 'return', 'returned', 'far_view'):
        samples = [frame for frame in frames.values()
                   if 'Bench.flight.' + phase in frame and 'Graphics.gpu' in frame]
        if not samples:
            raise RuntimeError('No GPU samples in phase: ' + phase)
        metrics = {}
        names = {name for frame in samples for name in frame
                 if not name.startswith(('Bench.', 'Renderer3D.view.'))}
        for name in sorted(names):
            values = sorted(frame[name] for frame in samples if name in frame)
            metrics[name] = {'median': statistics.median(values),
                             'p95': values[int((len(values) - 1) * .95)],
                             'p99': values[int((len(values) - 1) * .99)],
                             'maximum': values[-1]}
        intervals = [frame['Frame.interval'] for frame in samples if 'Frame.interval' in frame]
        result[phase] = {'frames': len(samples), 'metrics': metrics,
                         'intervals_above_60hz_budget': sum(value > 1000 / 60 + .5 for value in intervals),
                         'hitches_above_50ms': sum(value > 50 for value in intervals)}
    sizes = {(f['Renderer3D.viewport_width'], f['Renderer3D.viewport_height'])
             for f in frames.values() if 'Renderer3D.viewport_width' in f}
    if len(sizes) != 1:
        raise RuntimeError('Render size changed: ' + str(sizes))
    return result, list(next(iter(sizes)))


def main():
    repository = Path(__file__).resolve().parents[1]
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--binary', type=Path, default=repository / 'build/linux-release/demi')
    parser.add_argument('--output', type=Path, required=True)
    parser.add_argument('--voxels', choices=('on', 'off'), default='on')
    parser.add_argument('--cache-mib', type=int, default=1024)
    parser.add_argument('--width', type=int, default=2560)
    parser.add_argument('--height', type=int, default=1440)
    args = parser.parse_args()
    if args.cache_mib <= 0 or not 1 <= args.width <= 65535 or not 1 <= args.height <= 65535:
        parser.error("Require a positive cache budget and render dimensions from 1 to 65535")
    output = args.output.resolve()
    output.parent.mkdir(parents=True, exist_ok=True)
    if output.with_suffix('.csv').exists():
        parser.error('Output already exists; choose a fresh stem')
    with tempfile.TemporaryDirectory(prefix='demi-foliage-flight-') as temporary:
        scratch = Path(temporary)
        project = scratch / 'project'
        subprocess.run(['cp', '-a', '--reflink=auto',
                        str(repository / 'examples/terrain_3d'), str(project)], check=True)
        project_file = project / 'demi.project.json'
        document = json.loads(project_file.read_text())
        document['package_registry'] = str(repository / 'packages')
        document['display'] = {'vsync': True}
        project_file.write_text(json.dumps(document, indent=2) + '\n')
        script = (repository / 'scripts/probes/terrain_ground_flight.lua').read_text()
        script = script.replace('local Flight = {}',
                                'local Application = require("demi.application")\nlocal Flight = {}')
        script = script.replace('function Flight:on_start()',
                                'function Flight:on_start()\n  Application.set_max_fps(60)')
        script = script.replace('  local t = self.elapsed + dt',
                                '  local t = self.elapsed + dt\n'
                                '  if t >= 100 then\n    Application.quit()\n    return\n  end')
        script = script.replace('  local y = hit.point[2] + 3',
                                '  local y = hit.point[2] + 3\n'
                                '  if t >= 80 then\n    phase = "far_view"\n    y = hit.point[2] + 900\n  end')
        original_aim = '    Transform.look_at("camera", x + math.sin(1.16), y + .02, z + math.cos(1.16))'
        script = script.replace(original_aim,
                                '    if phase == "far_view" then\n'
                                '      Transform.look_at("camera", x + math.sin(1.16) * 1200,\n'
                                '        y - 400, z + math.cos(1.16) * 1200)\n'
                                '    else\n' + original_aim + '\n    end')
        (project / 'scripts/alpine_flight.lua').write_text(script)
        environment = os.environ.copy()
        environment['DEMI_FOLIAGE_VOXELS'] = '1' if args.voxels == 'on' else '0'
        environment['DEMI_FOLIAGE_CACHE_MIB'] = str(args.cache_mib)
        environment['SDL_VIDEODRIVER'] = 'x11'
        for name in ('XDG_DATA_HOME', 'XDG_CONFIG_HOME', 'XDG_CACHE_HOME'):
            directory = scratch / name
            directory.mkdir()
            environment[name] = str(directory)
        command = [str(args.binary.resolve()), 'run', '--project', str(project_file),
                   '--window-size', f'{args.width}x{args.height}',
                   '--profile-frames', str(output.with_suffix('.csv'))]
        captures = set()
        with output.with_suffix('.log').open('w') as log:
            process = subprocess.Popen(command, env=environment,
                                       stdout=log, stderr=subprocess.STDOUT)
            deadline = time.monotonic() + 300
            try:
                while process.poll() is None:
                    if time.monotonic() >= deadline:
                        raise TimeoutError('Foliage flight exceeded 300 seconds')
                    trace = output.with_suffix('.csv')
                    if trace.exists():
                        with trace.open('rb') as capture:
                            capture.seek(max(0, trace.stat().st_size - 128 * 1024))
                            tail = capture.read().decode(errors='replace')
                        for phase in ('settled', 'far_view'):
                            if phase in captures or 'Bench.flight.' + phase not in tail:
                                continue
                            windows = subprocess.run(
                                ['xdotool', 'search', '--all', '--onlyvisible', '--pid', str(process.pid)],
                                text=True, capture_output=True, check=False).stdout.split()
                            if len(windows) == 1:
                                owner = subprocess.check_output(
                                    ['xdotool', 'getwindowpid', windows[0]], text=True).strip()
                                if owner != str(process.pid):
                                    raise RuntimeError('Capture window ownership changed')
                                destination = output.parent / (output.name + '-' + phase + '.png')
                                subprocess.run(['import', '-window', windows[0], '-resize',
                                                '1600x', str(destination)], check=True)
                                captures.add(phase)
                    time.sleep(.5)
                if process.returncode:
                    raise RuntimeError('Runtime failed; see ' + str(output.with_suffix('.log')))
            finally:
                if process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(timeout=5)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait(timeout=5)
        phases, size = summarize(output.with_suffix('.csv'))
        if size != [args.width, args.height]:
            raise RuntimeError('Unexpected physical render size: ' + str(size))
        report = {'binary': str(args.binary.resolve()), 'configuration': 'Release (verify build)',
                  'voxel_foliage': args.voxels, 'foliage_cache_mib': args.cache_mib, 'vsync': True, 'requested_max_fps': 60,
                  'render_size': size, 'phases': phases}
        output.with_suffix('.json').write_text(json.dumps(report, indent=2) + '\n')
        print(json.dumps({'report': str(output.with_suffix('.json')), 'render_size': size}))


if __name__ == '__main__':
    main()
