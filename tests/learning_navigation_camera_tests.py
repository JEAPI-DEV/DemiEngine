"""Real training-camera visibility across dynamic layout resets; requires Vulkan."""

import argparse
from pathlib import Path

import numpy as np

from demi_learning.environment import DemiEnv


def check_layout(image, layout_id):
    assert image.shape == (64, 64, 3) and image.dtype == np.uint8
    assert layout_id.startswith("grid8:")
    occupied = {int(value) for value in layout_id[len("grid8:"):].split(".")}
    expected_color = np.array([179, 89, 38], dtype=np.int16)
    for row in range(8):
        for column in range(8):
            # The authored camera is centered at zero with half-height five.
            world_x, world_y = column - 3.5, row - 3.5
            pixel_x = int((world_x + 5) / 10 * 64)
            pixel_y = int((5 - world_y) / 10 * 64)
            patch = image[pixel_y - 1:pixel_y + 2, pixel_x - 1:pixel_x + 2].astype(np.int16)
            wall_pixels = int(np.all(np.abs(patch - expected_color) < 5, axis=2).sum())
            is_wall = row * 8 + column in occupied
            assert (is_wall and wall_pixels >= 5) or (not is_wall and wall_pixels == 0), (
                f"Training camera obstacle mismatch layout={layout_id} cell=({column},{row}) "
                f"expected_wall={is_wall} brown_pixels={wall_pixels}/9")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[1] / "examples/neural_navigation"
    if args.output:
        args.output.mkdir(parents=True, exist_ok=True)
    with DemiEnv(project, "script://scripts/learning.lua", ticks_per_action=6, max_steps=160,
                 camera={"entity": "camera", "width": 64, "height": 64, "key": "rgb"},
                 context={"training": True, "map_pool": "train", "supervision": False}) as env:
        first_identity = None
        for seed in (8203, 8204, 8203):
            observation, info = env.reset(seed=seed)
            image = observation["rgb"]
            if args.output:
                (args.output / f"{seed}.ppm").write_bytes(b"P6\n64 64\n255\n" + image.tobytes())
            check_layout(image, info["layout_id"])
            if first_identity is None:
                first_identity = info["layout_id"]
            elif seed == 8203:
                assert info["layout_id"] == first_identity
            else:
                assert info["layout_id"] != first_identity
    print("Native training camera includes enabled obstacles and clears old layout cells across resets")


if __name__ == "__main__":
    main()
