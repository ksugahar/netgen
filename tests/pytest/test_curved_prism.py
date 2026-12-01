import pytest

ngs = pytest.importorskip("ngsolve")
occ = pytest.importorskip("netgen.occ")
from netgen.meshing import BoundaryLayerParameters


def _curved_prism_mesh(order):
    cyl = occ.Cylinder(occ.Pnt(0, 0, 0), occ.Z, r=0.5, h=1.0)
    cyl.faces.name = "side"
    cyl.faces.Min(occ.Z).name = "bot"
    cyl.faces.Max(occ.Z).name = "top"
    ngmesh = occ.OCCGeometry(cyl).GenerateMesh(
        maxh=0.25,
        boundary_layers=[BoundaryLayerParameters(boundary="side", thickness=[0.05])])
    mesh = ngs.Mesh(ngmesh)
    mesh.Curve(order)
    return mesh


@pytest.mark.parametrize("order", [2, 3])
def test_curved_prisms_agree_on_shared_edges(order):
    """A curved quad face of a prism must not move the edge opposite to it:
    every element sharing an edge maps its points to the same place."""
    mesh = _curved_prism_mesh(order)
    ref = [(1, 0, 0), (0, 1, 0), (0, 0, 0), (1, 0, 1), (0, 1, 1), (0, 0, 1)]
    edges = [(0, 1), (1, 2), (2, 0), (3, 4), (4, 5), (5, 3), (0, 3), (1, 4), (2, 5)]
    ts = [0.25, 0.5, 0.75]
    pts = [tuple((1 - t) * ref[a][k] + t * ref[b][k] for k in range(3))
           for a, b in edges for t in ts]
    ir = ngs.IntegrationRule(pts, [0] * len(pts))
    mapped = ngs.CF((ngs.x, ngs.y, ngs.z))(
        mesh.MapToAllElements({ngs.ET.PRISM: ir}, ngs.VOL))
    prisms = [el for el in mesh.Elements(ngs.VOL) if el.type == ngs.ET.PRISM]
    assert prisms and len(mapped) == len(prisms) * len(pts)

    seen = {}
    worst = 0.0
    for e, el in enumerate(prisms):
        v = [p.nr for p in el.vertices]
        for i, (a, b) in enumerate(edges):
            key = (v[a], v[b]) if v[a] < v[b] else (v[b], v[a])
            row = [mapped[e * len(pts) + i * len(ts) + j] for j in range(len(ts))]
            if v[a] > v[b]:
                row = row[::-1]
            if key in seen:
                worst = max(worst, max(sum((p - q) ** 2 for p, q in zip(r, s)) ** 0.5
                                       for r, s in zip(row, seen[key])))
            else:
                seen[key] = row
    assert worst < 1e-12, worst


def _prism_with_curved_top(path, order, coefficient=0.03):
    """One prism whose top triangle carries order-`order` face bubbles, written
    as a .vol with a curvedelements section (no geometry needed). Global
    point numbers are scrambled so the sorted face vertices differ from the
    local order."""
    from netgen.meshing import Mesh, MeshPoint, FaceDescriptor, Element2D, Element3D
    from netgen.csg import Pnt

    local = [(0, 0, 0), (1, 0, 0), (0, 1, 0), (0, 0, 1), (1, 0, 1), (0, 1, 1)]
    perm = [4, 0, 5, 2, 3, 1]          # local vertex i is the perm[i]-th point added
    m = Mesh(dim=3)
    pids = [None] * 6
    for k in sorted(range(6), key=lambda i: perm[i]):
        pids[k] = m.Add(MeshPoint(Pnt(*local[k])))
    fd = m.Add(FaceDescriptor(surfnr=1, domin=1, domout=0, bc=1))
    m.Add(Element3D(1, pids))
    for face in [(0, 2, 1), (3, 4, 5), (0, 1, 4, 3), (1, 2, 5, 4), (2, 0, 3, 5)]:
        m.Add(Element2D(fd, [pids[i] for i in face]))
    m.Save(path)
    vnr = [p.nr - 1 for p in pids]     # 0-based, as ngsolve numbers vertices

    top = sorted(vnr[i] for i in (3, 4, 5))
    faces = [sorted(v.nr for v in f.vertices) for f in ngs.Mesh(path).faces]
    nedges = len(ngs.Mesh(path).edges)
    ftop = faces.index(top)
    ndof = (order - 1) * (order - 2) // 2
    coefs = [(coefficient * (j + 1), -0.02 * (j + 2), 0.05 + 0.01 * j) for j in range(ndof)]

    def arr(values):
        return [str(len(values))] + [str(v) for v in values]

    faceorder = [order if f == ftop else 1 for f in range(len(faces))]
    faceindex = [0] * (ftop + 1) + [ndof] * (len(faces) - ftop)
    sec = (["curvedelements"] + arr([1] * nedges) + arr(faceorder)
           + arr([0] * (nedges + 1)) + arr(faceindex) + ["0"]
           + [str(ndof)] + ["%.17g" % c for v in coefs for c in v]
           + ["0", str(order), "f", "t"])
    text = open(path).read().replace("endmesh", "\n".join(sec) + "\n\nendmesh")
    open(path, "w").write(text)
    return ngs.Mesh(path), vnr


@pytest.mark.parametrize("order", [3, 4, 5])
def test_curved_prism_triangle_face_matches_surface(order, tmp_path):
    """A prism triangle face and the surface triangle on it read the same face
    coefficients and must map every point of the face to the same place."""
    mesh, vnr = _prism_with_curved_top(str(tmp_path / "prism.vol"), order)
    X = ngs.CF((ngs.x, ngs.y, ngs.z))
    vol = mesh.GetTrafo(ngs.ElementId(ngs.VOL, 0))
    top = [vnr[i] for i in (3, 4, 5)]
    sel = [s for s in mesh.Elements(ngs.BND) if sorted(v.nr for v in s.vertices) == sorted(top)]
    assert len(sel) == 1
    sv = [v.nr for v in sel[0].vertices]
    srf = mesh.GetTrafo(ngs.ElementId(ngs.BND, sel[0].nr))
    worst, bulge = 0.0, 0.0
    for w in [(0.2, 0.3, 0.5), (0.6, 0.1, 0.3), (0.15, 0.7, 0.15), (1 / 3, 1 / 3, 1 / 3)]:
        lam = {v: w[k] for k, v in enumerate(sorted(top))}
        ps = X(srf(lam[sv[0]], lam[sv[1]]))
        pv = X(vol(lam[vnr[3]], lam[vnr[4]], 1.0))
        worst = max(worst, max(abs(a - b) for a, b in zip(ps, pv)))
        bulge = max(bulge, abs(ps[2] - 1))
    assert bulge > 1e-3          # the face really is curved
    assert worst < 1e-12, worst


def test_curved_mesh_save_preserves_coefficient_precision(tmp_path):
    coefficient = 0.031234567891234567
    original = tmp_path / "input.vol"
    saved = tmp_path / "saved.vol"
    mesh, _ = _prism_with_curved_top(str(original), 3, coefficient=coefficient)
    mesh.ngmesh.Save(str(saved))

    section = saved.read_text().split("curvedelements", 1)[1].split("endmesh", 1)[0]
    values = [float(token) for token in section.split() if token not in {"f", "t"}]
    assert coefficient in values, (coefficient, min(values, key=lambda value: abs(value - coefficient)))
