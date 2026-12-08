"""Check that native refit improves the callback sphere geometry."""
from test_callback_curving import curved_sphere


def test_geometric_refit_improves_unit_sphere():
    mesh = curved_sphere()
    stats = mesh.GeometricRefit()
    assert stats["edges_accepted"] > 0, stats
    assert stats["faces_accepted"] > 0, stats
    assert stats["face_dist_after"] < stats["face_dist_before"], stats
