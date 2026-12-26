import json
import os
from collections import Counter

import pytest

from netgen.meshing import IdentificationType, NgException


@pytest.mark.skipif(
    os.environ.get("NETGEN_TEST_METIS") != "1",
    reason="requires a build with METIS",
)
@pytest.mark.parametrize("parts", [2, 8, 32])
@pytest.mark.parametrize("prisms, graph_kway", [(False, False), (True, False), (False, True)])
def test_volume_partition(parts, prisms, graph_kway):
    if graph_kway and os.environ.get("NETGEN_TEST_METIS_COEXISTENCE") != "1":
        pytest.skip("requires the independent METIS extension")
    occ = pytest.importorskip("netgen.occ")
    if prisms:
        shape = occ.Cylinder((0, 0, 0), occ.Z, 1, 1)
        shape.faces.Min(occ.Z).Identify(
            shape.faces.Max(occ.Z), "", IdentificationType.CLOSESURFACES
        )
    else:
        shape = occ.Box((0, 0, 0), (1, 1, 1))
    mesh = occ.OCCGeometry(shape).GenerateMesh(maxh=0.15)
    elements = list(mesh.Elements3D())
    assert any(len(element.vertices) == (6 if prisms else 4) for element in elements)
    with pytest.raises(NgException, match="no volume partition"):
        mesh.GetVolumePartition()

    mesh.Partition(parts)
    labels = mesh.GetVolumePartition()
    assert len(labels) == len(elements)
    assert set(labels) == set(range(parts))
    mesh.Partition(parts)
    assert mesh.GetVolumePartition() == labels

    if not prisms:
        counts = Counter(labels)
        # At 32 parts the upstream balance and cut count are measurements.
        if parts < 32:
            assert max(counts.values()) <= 1.15 * len(elements) / parts
        vertices = [tuple(v.nr for v in el.vertices) for el in elements]
        points = {v.nr: tuple(mesh[v].p) for el in elements for v in el.vertices}
        centers = [tuple(sum(points[v][d] for v in el) / 4 for d in range(3))
                   for el in vertices]
        baseline = coordinate_bisection(centers, parts)
        neighbors = tetrahedron_neighbors(vertices)
        if parts < 32:
            assert cut_faces(neighbors, labels) < cut_faces(neighbors, baseline)
        elif not graph_kway:
            adjacency = [[] for _ in elements]
            for i, j in neighbors:
                adjacency[i].append(j)
                adjacency[j].append(i)
            assert quality(labels, adjacency, neighbors)["disconnected_parts"] == 0
        if graph_kway:
            import _metis_coexistence

            adjacency = [[] for _ in elements]
            for i, j in neighbors:
                adjacency[i].append(j)
                adjacency[j].append(i)
            offsets, indices = [0], []
            for row in adjacency:
                indices.extend(row)
                offsets.append(len(indices))
            other_labels = _metis_coexistence.partition(offsets, indices, parts)
            assert len(other_labels) == len(elements)
            assert set(other_labels) == set(range(parts))
            assert quality(other_labels, adjacency, neighbors)["max_to_mean"] <= 1.15
            mesh.Partition(parts)
            assert mesh.GetVolumePartition() == labels
            print(json.dumps({
                "parts": parts,
                "netgen": quality(labels, adjacency, neighbors),
                "graph_kway": quality(other_labels, adjacency, neighbors),
            }))


def tetrahedron_neighbors(vertices):
    owner = {}
    neighbors = []
    for i, element in enumerate(vertices):
        for opposite in range(4):
            face = tuple(sorted(element[:opposite] + element[opposite + 1:]))
            if face in owner:
                neighbors.append((owner.pop(face), i))
            else:
                owner[face] = i
    return neighbors


def cut_faces(neighbors, labels):
    return sum(labels[i] != labels[j] for i, j in neighbors)


def coordinate_bisection(centers, parts):
    labels = [0] * len(centers)

    def split(indices, first, count):
        if count == 1:
            for i in indices:
                labels[i] = first
            return
        axis = max(range(3), key=lambda d: max(centers[i][d] for i in indices)
                                         - min(centers[i][d] for i in indices))
        indices.sort(key=lambda i: centers[i][axis])
        middle = len(indices) // 2
        half = count // 2
        split(indices[:middle], first, half)
        split(indices[middle:], first + half, half)

    split(list(range(len(centers))), 0, parts)
    return labels


def quality(labels, adjacency, neighbors):
    counts = Counter(labels)
    seen = set()
    components = Counter()
    for start, part in enumerate(labels):
        if start in seen:
            continue
        components[part] += 1
        pending = [start]
        seen.add(start)
        while pending:
            for other in adjacency[pending.pop()]:
                if labels[other] == part and other not in seen:
                    seen.add(other)
                    pending.append(other)
    return {
        "cut_faces": cut_faces(neighbors, labels),
        "max_to_mean": max(counts.values()) * len(counts) / len(labels),
        "disconnected_parts": sum(n > 1 for n in components.values()),
    }
