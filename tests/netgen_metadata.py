"""Provide dynamic dependencies for the fork wheel."""

from __future__ import annotations

import os
import sys

# scikit-build-core only keeps provider-path on sys.path while importing this
# module, so resolve and import ``utils`` (tests/utils.py) now, at import time.
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import utils  # noqa: E402

__all__ = ["dynamic_metadata", "get_requires_for_dynamic_metadata"]


def __dir__() -> list[str]:
    return __all__


def dynamic_metadata(field: str, settings: dict | None = None) -> str | list[str]:
    if settings:
        msg = "No inline configuration is supported"
        raise ValueError(msg)

    if field == "dependencies":
        return [utils.get_occt_requirement(), "numpy"]

    msg = "Only the 'dependencies' field is supported"
    raise ValueError(msg)


def get_requires_for_dynamic_metadata(_settings: dict | None = None) -> list[str]:
    # The OCC requirement is read from project metadata.
    return []
