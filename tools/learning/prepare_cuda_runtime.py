#!/usr/bin/env python3
"""Stage installed NVIDIA wheel redistributables for Demi's native CUDA runtime."""

import argparse
import hashlib
import importlib.metadata
import os
import re
import shlex
import shutil
import tempfile
from pathlib import Path

# These are runtime dependencies, not the CUDA driver, compiler or PyTorch.
PACKAGES = {
    "nvidia-cuda-runtime-cu12": ("libcudart",),
    "nvidia-cublas-cu12": ("libcublas",),
    "nvidia-cudnn-cu12": ("libcudnn",),
    "nvidia-cufft-cu12": ("libcufft",),
    "nvidia-curand-cu12": ("libcurand",),
    "nvidia-nvjitlink-cu12": ("libnvJitLink",),
    "nvidia-cuda-nvrtc-cu12": ("libnvrtc",),
}
SHARED_LIBRARY = re.compile(r".+\.so(?:\.[0-9]+)*$")


def digest(path):
    with path.open("rb") as source:
        return hashlib.file_digest(source, "sha256").hexdigest()


def installed_files(name, prefixes):
    distribution = importlib.metadata.distribution(name)
    libraries, notices = [], []
    for entry in distribution.files or ():
        path = Path(distribution.locate_file(entry))
        basename = path.name
        if basename.startswith(prefixes) and SHARED_LIBRARY.fullmatch(basename):
            if not path.is_file():
                raise RuntimeError(f"Missing installed library: {path}")
            libraries.append(path)
        lowered = basename.lower()
        if lowered.startswith(("license", "licence", "notice", "thirdparty", "third_party")):
            if not path.is_file():
                raise RuntimeError(f"Missing installed legal notice: {path}")
            notices.append(path)
    if not libraries:
        raise RuntimeError(f"{name} has no supported runtime shared libraries")
    if not notices:
        raise RuntimeError(f"{name} has no installed license/notices; refusing incomplete redistribution")
    return distribution.version, sorted(libraries), sorted(notices)


def prepare(output):
    output = output.resolve()
    if output.exists():
        raise FileExistsError(f"Output already exists: {output}; choose a new staging directory")
    # Inspect everything before copying multi-gigabyte redistributables.
    installed = {name: installed_files(name, prefixes) for name, prefixes in PACKAGES.items()}
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".cuda-runtime-", dir=output.parent) as temporary:
        staging = Path(temporary) / "distribution"
        libraries = staging / "lib"
        libraries.mkdir(parents=True)
        license_sections, notice_sections = [], []
        copied = {}
        for name, (version, sources, legal_files) in installed.items():
            for source in sources:
                checksum = digest(source)
                if source.name in copied:
                    if copied[source.name] != checksum:
                        raise RuntimeError(f"Conflicting shared library basename: {source.name}")
                    continue
                shutil.copyfile(source, libraries / source.name)
                copied[source.name] = checksum
            heading = f"{name} {version}"
            license_sections.append(heading + "\n" + "=" * len(heading))
            notice_sections.append(heading + "\nInstalled Python distribution; no driver/toolchain included.")
            for legal in legal_files:
                text = legal.read_text(encoding="utf-8")
                if not text.strip():
                    raise RuntimeError(f"Empty legal notice: {legal}")
                license_sections.append(f"\n--- {legal.name} ---\n{text}")
                notice_sections.append(f"Legal document included in LICENSE: {legal.name}")
            for source in sources:
                notice_sections.append(f"{source.name} sha256={copied[source.name]}")
        (staging / "LICENSE").write_text("\n\n".join(license_sections) + "\n", encoding="utf-8")
        (staging / "ThirdPartyNotices.txt").write_text(
            "NVIDIA wheel inference redistributables\n\n" + "\n".join(notice_sections) + "\n",
            encoding="utf-8",
        )
        staging.rename(output)
    return output


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=Path("build/learning/cuda-runtime"),
                        help="New ignored staging directory; must not already exist")
    args = parser.parse_args()
    try:
        output = prepare(args.output)
    except (importlib.metadata.PackageNotFoundError, OSError, RuntimeError) as error:
        parser.exit(1, f"CUDA runtime staging failed: {error}\n")
    print(f"DEMI_NEURAL_GPU_LIBRARY_DIRS={shlex.quote(str(output))}")
    library_path = str(output / "lib")
    if os.environ.get("LD_LIBRARY_PATH"):
        library_path += ":" + os.environ["LD_LIBRARY_PATH"]
    print(f"export LD_LIBRARY_PATH={shlex.quote(library_path)}")


if __name__ == "__main__":
    main()
