"""Backward-compatible entry point for the default asset generator."""

from pathlib import Path
import sys

REPOSITORY = Path(__file__).resolve().parents[2]
if str(REPOSITORY) not in sys.path:
    sys.path.insert(0, str(REPOSITORY))

from tools.assets.generate.prepare import main, prepare_resources

__all__ = ["main", "prepare_resources"]

if __name__ == "__main__":
    main()
