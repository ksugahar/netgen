import gzip

import pytest
from netgen.meshing import Mesh


@pytest.mark.parametrize("newline", [b"\n", b"\r\n"])
def test_vol_label_newlines(tmp_path, newline):
    lines = [
        b"mesh3d", b"dimension", b"3",
        b"surfaceelements", b"1", b"1 1 1 0 3 1 2 3",
        b"volumeelements", b"1", b"1 4 1 2 3 4",
        b"points", b"4", b"0 0 0", b"1 0 0", b"0 1 0", b"0 0 1",
        b"materials", b"1", b"1 core steel",
        b"bcnames", b"1", b"1 front face",
        b"cd2names", b"1", b"1 source edge",
        b"cd3names", b"1", b"1 probe point ",
        b"endmesh", b"",
    ]
    path = tmp_path / "labels.vol.gz"
    with gzip.open(path, "wb") as stream:
        stream.write(newline.join(lines))

    mesh = Mesh()
    mesh.Load(str(path))
    assert mesh.GetMaterial(1) == "core steel"
    assert mesh.GetBCName(0) == "front face"
    assert mesh.GetCD2Name(0) == "source edge"
    assert mesh.GetCD3Name(0) == "probe point "
