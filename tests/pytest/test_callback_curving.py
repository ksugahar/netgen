"""Exercise callback geometry and segment parameter validation."""
import math

import pytest

from netgen.csg import CSGeometry, Pnt, Sphere
from netgen.meshing import AttachCallbackGeometry, Mesh, SetCurveSegmentParameters


def curved_sphere():
    geo = CSGeometry()
    geo.Add(Sphere(Pnt(0, 0, 0), 1))
    mesh = geo.GenerateMesh(maxh=0.6)
    calls = []

    def normal(surface, x, y, z):
        radius = math.hypot(x, y, z)
        return x / radius, y / radius, z / radius

    def project(surface, x, y, z, u, v, hinted):
        calls.append(hinted)
        return (*normal(surface, x, y, z), u, v)

    AttachCallbackGeometry(mesh, mesh.GetNFaceDescriptors(), project, normal)
    mesh.Curve(3)
    assert mesh.GetCurveOrder() == 3
    assert calls, "curving did not call the attached geometry"
    return mesh


def test_attachment_calls_geometry():
    curved_sphere()


def test_callback_mesh_rejects_an_invalid_segment_index():
    with pytest.raises(IndexError, match="Segment index"):
        SetCurveSegmentParameters(Mesh(dim=3), -1, (0.0, 1.0))
