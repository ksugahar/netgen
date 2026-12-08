"""Copy all edge and face modes on a translated pair of order-four triangles."""
from netgen.meshing import Mesh


def test_copy_periodic_curvature(tmp_path):
    edge = tuple((0., 0., length / mode) for length in (0.03, 0.06, 0.09)
                 for mode in (1, 2, 3))
    face = ((.005, .0035, .0036666666666666666),
            (.0025, .0023333333333333335, .00275),
            (.0016666666666666668, .00175, .0022))
    zero = (0., 0., 0.)
    layout = "6 4 4 4 4 4 4 2 4 4 7 0 3 6 9 12 15 18 3 0 3 6"
    source = tmp_path / "pair.vol"
    source.write_text(
        "mesh3d\ndimension\n3\nsurfaceelements\n2\n"
        "1 1 1 0 3 1 2 3\n2 2 1 0 3 4 5 6\n"
        "points\n6\n0 0 0\n1 0 0\n0 1 0\n0 0 1\n1 0 1\n0 1 1\n"
        f"curvedelements\n{layout}\n18\n"
        + "\n".join(" ".join(map(str, row)) for row in edge + (zero,) * 9)
        + "\n6\n"
        + "\n".join(" ".join(map(str, row)) for row in face + (zero,) * 3)
        + "\n0\n4\nf\nt\nendmesh\n", encoding="ascii")
    mesh = Mesh()
    mesh.Load(str(source))
    assert mesh.CopyPeriodicCurvature([(1, 2, 3)], [(4, 5, 6)]) == 12
    result = tmp_path / "result.vol"
    mesh.Save(str(result))
    data = result.read_text(encoding="ascii").split("curvedelements", 1)[1].split()
    assert data[:len(layout.split())] == layout.split()
    cursor = len(layout.split())
    assert data[cursor] == "18"
    cursor += 1
    assert list(map(float, data[cursor:cursor + 54])) == [x for row in edge * 2 for x in row]
    cursor += 54
    assert data[cursor] == "6"
    assert list(map(float, data[cursor + 1:cursor + 19])) == [x for row in face * 2 for x in row]
