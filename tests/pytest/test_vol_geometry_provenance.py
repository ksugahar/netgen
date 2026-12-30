from netgen.csg import unit_cube
from netgen.meshing import Mesh, NetgenGeometry


def test_load_without_archive_does_not_inherit_geometry(tmp_path):
    generated = unit_cube.GenerateMesh(maxh=0.6)
    generated.SetGeometry(None)
    filename = str(tmp_path / "plain.vol")
    generated.Save(filename)

    loaded = Mesh(dim=3)
    loaded.Load(filename)
    assert type(loaded.GetGeometry()) is NetgenGeometry
