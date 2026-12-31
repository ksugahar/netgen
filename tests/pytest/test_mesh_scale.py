import pytest

from netgen.meshing import IdentificationType, Mesh


@pytest.mark.parametrize("kind", ["tet", "prism", "flat"])
@pytest.mark.parametrize("load_first", [False, True])
def test_mesh_scale(kind, load_first, tmp_path):
    occ = pytest.importorskip("netgen.occ")
    ngs = pytest.importorskip("ngsolve")
    if kind == "prism":
        shape = occ.Cylinder((0, 0, 0), occ.Z, 1, 1)
        shape.faces.Min(occ.Z).Identify(
            shape.faces.Max(occ.Z), "", IdentificationType.CLOSESURFACES
        )
    else:
        shape = occ.Sphere((0, 0, 0), 1)
    geometry = occ.OCCGeometry(shape)
    mesh = geometry.GenerateMesh(maxh=0.5)
    vertices = 6 if kind == "prism" else 4
    assert any(len(element.vertices) == vertices for element in mesh.Elements3D())

    def volume(netgen_mesh):
        return ngs.Integrate(1, ngs.Mesh(netgen_mesh), order=12)

    if kind != "flat":
        linear_volume = volume(mesh)
        ngs.Mesh(mesh).Curve(3)
        assert abs(volume(mesh) / linear_volume - 1) > 1e-6

    def roundtrip(netgen_mesh):
        path = str(tmp_path / "mesh.vol")
        netgen_mesh.Save(path)
        result = Mesh(dim=3)
        result.Load(path)
        return result

    if load_first:
        mesh = roundtrip(mesh)
    original_volume = volume(mesh)
    factor = 1e-3
    mesh.Scale(factor)
    for scaled in (mesh, roundtrip(mesh)):
        assert volume(scaled) / original_volume / factor**3 == pytest.approx(
            1, rel=0, abs=1e-12
        )


@pytest.mark.parametrize("refine", [False, True])
def test_copy_curved_mesh(refine):
    ngs = pytest.importorskip("ngsolve")
    occ = pytest.importorskip("netgen.occ")
    mesh = occ.OCCGeometry(occ.Sphere((0, 0, 0), 1)).GenerateMesh(maxh=0.5)
    original = ngs.Mesh(mesh)
    if refine:
        original.Refine()
    original.Curve(3)
    volume = ngs.Integrate(1, original, order=12)
    duplicate = mesh.Copy()
    assert ngs.Integrate(1, ngs.Mesh(duplicate), order=12) == pytest.approx(volume, rel=1e-12)
    duplicate.Scale(0.5)
    assert ngs.Integrate(1, original, order=12) == pytest.approx(volume, rel=1e-12)
