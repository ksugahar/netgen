import pickle

from netgen.csg import CSGeometry, OrthoBrick, Pnt


def test_new_csg_solid_archive():
    geo = CSGeometry()
    left = OrthoBrick(Pnt(0, 0, 0), Pnt(2, 1, 1))
    right = OrthoBrick(Pnt(1, 0, 0), Pnt(3, 1, 1))
    geo.Add((left * right).mat("overlap"))

    # Serialize before any traversal that could overwrite the new solids' flags.
    restored = pickle.loads(pickle.dumps(geo))
    mesh = restored.GenerateMesh(maxh=0.5)
    assert mesh.GetMaterial(1) == "overlap"
    assert mesh.ne > 0
