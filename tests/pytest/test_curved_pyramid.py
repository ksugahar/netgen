"""Check that pyramid volume transformations use their curved face traces."""
import pytest

ngs = pytest.importorskip("ngsolve")
from netgen.csg import Pnt
from netgen.meshing import Element2D, Element3D, FaceDescriptor, Mesh, MeshPoint


@pytest.mark.parametrize("order", [2, 3, 5])
def test_curved_pyramid_faces_match_surface(order, tmp_path):
    points = [(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0), (0, 0, 1)]
    surface_nodes = [(0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4), (0, 3, 2, 1)]
    native = Mesh(dim=3)
    permutation = (2, 4, 0, 3, 1)
    added = {i: native.Add(MeshPoint(Pnt(*points[i]))) for i in permutation}
    fd = native.Add(FaceDescriptor(surfnr=1, domin=1, domout=0, bc=1))
    native.Add(Element3D(1, [added[i] for i in range(len(points))]))
    for nodes in surface_nodes:
        native.Add(Element2D(fd, [added[i] for i in nodes]))
    path = tmp_path / "pyramid.vol"
    native.Save(str(path))
    linear = ngs.Mesh(str(path))

    def array(values):
        return [str(len(values)), *(str(v) for v in values)]

    nedges = len(linear.edges)
    face_offsets = [0]
    face_orders = []
    coefficients = []
    for face in linear.faces:
        if len(face.vertices) == 4:
            count = (order-1)**2
        else:
            count = (order-1)*(order-2)//2
        face_orders.append(order if count else 1)
        face_offsets.append(face_offsets[-1]+count)
        coefficients.extend(
            ((i+1)*0.0007, (i+2)*0.0005, (i+3)*0.001)
            for i in range(count)
        )
    section = [
        "curvedelements", *array([1]*nedges), *array(face_orders),
        *array([0]*(nedges+1)), *array(face_offsets), "0", str(len(coefficients)),
        *(str(value) for coeff in coefficients for value in coeff),
        "0", str(order), "f", "t",
    ]
    path.write_text(path.read_text().replace("endmesh", "\n".join(section)+"\nendmesh"),
                    encoding="utf-8", newline="\n")
    curved = ngs.Mesh(str(path))

    xyz = ngs.CF((ngs.x, ngs.y, ngs.z))
    volume = curved.GetTrafo(ngs.ElementId(ngs.VOL, 0))
    reference_vertices = {point.nr-1: points[i] for i, point in added.items()}
    for surface in curved.Elements(ngs.BND):
        vertices = [reference_vertices[v.nr] for v in surface.vertices]
        triangle = len(vertices) == 3
        # Reference faces are triangles or the unit square in the z=0 plane.
        origin = vertices[2] if triangle else vertices[0]
        endpoints = vertices[:2] if triangle else (vertices[1], vertices[3])
        tangents = [tuple(b-a for a,b in zip(origin,endpoint)) for endpoint in endpoints]
        face_curved = order > 2 or not triangle
        trace = curved.GetTrafo(ngs.ElementId(ngs.BND, surface.nr))
        bulge = 0.0
        for u, v in ((0.2, 0.3), (0.4, 0.13), (0.12, 0.65)):
            reference = tuple(a+u*du+v*dv for a,du,dv in zip(origin,*tangents))
            expected = xyz(trace(u,v))
            actual = xyz(volume(*reference))
            bulge = max(bulge, *(abs(a-b) for a,b in zip(expected,reference)))
            assert actual == pytest.approx(expected, abs=1e-12, rel=0)

            # Compare derivatives in the two exact reference tangent directions.
            volume_jac = ngs.specialcf.JacobianMatrix(3)(volume(*reference))
            surface_jac = (ngs.specialcf.JacobianMatrix(3, 2)(trace(u,v))
                           if face_curved else tuple(x for row in zip(*tangents) for x in row))
            for i in range(3):
                for j in range(2):
                    tangent = sum(volume_jac[3*i+k]*tangents[j][k] for k in range(3))
                    assert tangent == pytest.approx(surface_jac[2*i+j], abs=1e-12, rel=0)
        if face_curved:
            assert bulge > 1e-4
