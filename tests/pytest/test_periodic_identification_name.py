"""Check persisted periodic identification names."""
import pytest

from netgen.csg import CSGeometry, Pnt, Sphere
from netgen.meshing import Mesh


def test_periodic_identification_name_survives_save_and_load(tmp_path):
    geo = CSGeometry()
    geo.Add(Sphere(Pnt(0, 0, 0), 1))
    mesh = geo.GenerateMesh(maxh=1.0)
    vertex1, vertex2 = next(iter(mesh.Elements2D())).vertices[:2]
    with pytest.raises(ValueError, match="existing periodic"):
        mesh.SetPeriodicIdentificationName(1, "periodic_pair")
    mesh.AddPointIdentification(vertex1, vertex2, 1)
    mesh.SetPeriodicIdentificationName(1, "periodic_pair")
    first, second = tmp_path / "first.vol", tmp_path / "second.vol"
    mesh.Save(str(first))
    loaded = Mesh()
    loaded.Load(str(first))
    loaded.Save(str(second))
    for path in (first, second):
        text = path.read_text(encoding="utf-8")
        assert "periodic_pair" in text
    assert loaded.GetIdentifications() == mesh.GetIdentifications()
