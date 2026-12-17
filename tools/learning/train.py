#!/usr/bin/env python3
"""Native CLI bootstrap; project Lua owns all task and model configuration."""
import sys
from pathlib import Path

if "--native-module-dir" in sys.argv:
    position = sys.argv.index("--native-module-dir")
    sys.path.insert(0, str(Path(sys.argv[position + 1]).resolve()))
    del sys.argv[position:position + 2]

from demi_learning.backend import main

if __name__ == "__main__":
    main()
