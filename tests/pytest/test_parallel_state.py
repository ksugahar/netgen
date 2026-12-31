"""Guard shared state where even identical concurrent stores are undefined.

A successful numerical run cannot detect a race between two stores of true.
"""
from pathlib import Path


ROOT = Path(__file__).resolve().parents[2]


def test_refinement_flags():
    source = (ROOT / "libsrc/meshing/bisect.cpp").read_text(encoding="utf8")
    assert source.count("std::atomic<bool> hanging") == 2


def test_overlap_flags():
    source = (ROOT / "libsrc/meshing/meshclass.cpp").read_text(encoding="utf8")
    assert "atomic<bool> incons_layers" in source
    before, _ = source.split("overlap = 1;", 1)
    assert "lock_guard" in before.strip().splitlines()[-1]


def test_display_range():
    source = (ROOT / "libsrc/visualization/vssolution.cpp").read_text(encoding="utf8")
    reduction = source.split("double minv_local =", 1)[1].split("});", 1)[0]
    before, after = reduction.split("lock_guard", 1)
    assert "hasit = true" not in before and "hasit = true" in after
    assert "minv_local < minv)" not in before and "maxv_local > maxv)" not in before
