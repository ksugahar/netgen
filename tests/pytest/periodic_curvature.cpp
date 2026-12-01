#include "netgen_curving/periodic_copy.hpp"
#include <meshing.hpp>
#include <cmath>
#include <limits>
#include <sstream>

using namespace netgen;

int main ()
{
  std::istringstream input(R"(mesh3d
dimension
3
surfaceelements
2
1 1 1 0 3 1 2 3
2 2 1 0 3 6 5 4
points
6
0 0 0
1 0 0
0 1 0
0 1 1
1 0 1
0 0 1
curvedelements
6 3 3 3 3 3 3
2 3 3
7 0 2 4 6 8 10 12
3 0 1 2
12
1 2 3 4 5 6
7 8 9 10 11 12
13 14 15 16 17 18
19 20 21 22 23 24
25 26 27 28 29 30
31 32 33 34 35 36
2 1 1 1 0 0 0
0
3 f t
endmesh
)");
  Mesh mesh;
  mesh.Load(input);
  const std::vector<std::array<int, 3>> master{{1, 2, 3}}, slave{{6, 5, 4}};
  auto & curved = mesh.GetCurvedElements();
  auto bad = curved.GetFaceCoefficients(mesh.GetTopology().GetFace(SurfaceElementIndex::FromNr0(1)));
  const double original = bad[0](0);
  bad[0](0) = std::numeric_limits<double>::quiet_NaN();
  bool rejected = false;
  try
    {
      netgen_curving::copy_periodic_coefficients(mesh, master, slave);
    }
  catch (const Exception &)
    {
      rejected = true;
    }
  if (!rejected || !std::isnan(bad[0](0)))
    throw Exception("Nonfinite periodic coefficient was accepted or changed");
  bad[0](0) = original;

  bool overlap_rejected = false;
  try
    {
      netgen_curving::copy_periodic_coefficients(mesh, {master[0], slave[0]},
                                                {slave[0], master[0]});
    }
  catch (const Exception & error)
    {
      overlap_rejected = std::string(error.what()).find("coefficient source and destination overlap")
        != std::string::npos;
    }
  if (!overlap_rejected || bad[0](0) != original)
    throw Exception("Overlapping periodic ownership did not fail before writing");

  auto transfers = netgen_curving::copy_periodic_coefficients(mesh, master, slave);
  if (transfers.size() != 7)
    throw Exception("Expected six edge coefficients and one face coefficient");
  for (const auto & transfer : transfers)
    {
      const int expected_sign = !transfer.face && transfer.mode == 1 ? -1 : 1;
      if (transfer.sign != expected_sign)
        throw Exception("Wrong parity for reversed periodic edge");
      auto source = transfer.face
        ? curved.GetFaceCoefficients(FaceIndex::FromNr0(transfer.master))
        : curved.GetEdgeCoefficients(EdgeIndex::FromNr0(transfer.master));
      auto target = transfer.face
        ? curved.GetFaceCoefficients(FaceIndex::FromNr0(transfer.slave))
        : curved.GetEdgeCoefficients(EdgeIndex::FromNr0(transfer.slave));
      for (int axis = 0; axis < 3; ++axis)
        if (target[transfer.mode](axis) != expected_sign * source[transfer.mode](axis))
          throw Exception("Periodic coefficient differs from its translated source");
    }
}
