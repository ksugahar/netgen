#include <catch2/catch.hpp>
#include <meshing.hpp>
#include <sstream>

using namespace netgen;

namespace
{
const std::string prism_fixture = R"(mesh3d
dimension
3
surfaceelements
5
1 1 1 0 3 5 6 1
1 1 1 0 3 3 4 2
1 1 1 0 4 5 1 4 3
1 1 1 0 4 1 6 2 4
1 1 1 0 4 6 5 3 2
volumeelements
1
1 6 5 1 6 3 4 2
points
6
1 0 0
0 1 1
0 0 1
1 0 1
0 0 0
0 1 0
)";

void LoadCurvedPrism (Mesh& mesh, const MeshTopology& topology, FaceIndex target, int order, int modes)
{
  const int ne = topology.GetNEdges();
  const int nf = topology.GetNFaces();
  std::ostringstream archive;
  archive << "curvedelements\n"
          << ne;
  for (int i = 0; i < ne; i++)
    archive << " 1";
  archive << '\n'
          << nf;
  for (int i = 0; i < nf; i++)
    archive << ' ' << (i == target.Nr0() ? order : 1);
  archive << '\n'
          << ne + 1;
  for (int i = 0; i <= ne; i++)
    archive << " 0";
  archive << '\n'
          << nf + 1;
  for (int i = 0; i <= nf; i++)
    archive << ' ' << (i > target.Nr0() ? modes : 0);
  archive << "\n0\n"
          << modes;
  for (int i = 0; i < modes; i++)
    archive << " 0 0 " << 0.05 * (i + 1);
  archive << "\n0\n"
          << order << " f t\nendmesh\n";
  std::istringstream fixture(prism_fixture + archive.str());
  mesh.Load(fixture);
}
} // namespace

TEST_CASE("Curved prism triangle agrees with its surface")
{
  std::istringstream input(prism_fixture + "endmesh\n");
  Mesh linear;
  linear.Load(input);
  const auto& topology = linear.GetTopology();
  auto surface_index = SurfaceElementIndex::FromNr0(0);
  int top_surfaces = 0;
  for (auto index : linear.SurfaceElements().Range())
    {
      const auto& face = linear[index];
      if (face.GetNP() == 3 && linear.Point(face[0])(2) == 1 && linear.Point(face[1])(2) == 1 && linear.Point(face[2])(2) == 1)
        {
          surface_index = index;
          ++top_surfaces;
        }
    }
  REQUIRE(top_surfaces == 1);
  const auto top = topology.GetFace(surface_index);
  for (int order : {3, 4, 5})
    {
      CAPTURE(order);
      Mesh mesh;
      LoadCurvedPrism(mesh, topology, top, order, (order - 1) * (order - 2) / 2);
      auto& curved = mesh.GetCurvedElements();
      double bulge = 0;
      for (const auto& sample : {Point<2>(0.2, 0.3), Point<2>(0.6, 0.1), Point<2>(0.15, 0.7)})
        {
          CAPTURE(sample);
          Point<3> surface, volume;
          curved.CalcSurfaceTransformation(sample, surface_index, surface);
          const auto& face = mesh[surface_index];
          const auto& prism = mesh[ElementIndex::FromNr0(0)];
          const double weights[] = {sample(0), sample(1), 1 - sample(0) - sample(1)};
          double u = 0, v = 0;
          for (int j = 0; j < 3; j++)
            {
              if (face[j] == prism[3])
                u = weights[j];
              if (face[j] == prism[4])
                v = weights[j];
            }
          curved.CalcElementTransformation(Point<3>(u, v, 1),
                                           ElementIndex::FromNr0(0),
                                           volume);
          CAPTURE(surface, volume, mesh[ElementIndex::FromNr0(0)]);
          bulge = std::max(bulge, std::abs(surface(2) - 1));
          CHECK(Dist(volume, surface) < 1e-12);
        }
      CHECK(bulge > 1e-3);
    }
}

TEST_CASE("Curved prism quadrilateral preserves the opposite edge")
{
  std::istringstream input(prism_fixture + "endmesh\n");
  Mesh linear;
  linear.Load(input);
  const auto& topology = linear.GetTopology();
  const auto element = ElementIndex::FromNr0(0);
  const auto& prism = linear[element];
  auto side = SurfaceElementIndex::FromNr0(0);
  int comparisons = 0;
  for (auto surface : linear.SurfaceElements().Range())
    {
      const auto& face = linear[surface];
      if (face.GetNP() != 4)
        continue;
      bool has_bottom = false, has_top = false;
      for (int j = 0; j < 4; ++j)
        {
          has_bottom |= face[j] == prism[2];
          has_top |= face[j] == prism[5];
        }
      if (has_bottom || has_top)
        continue;
      side = surface;
      ++comparisons;
    }
  REQUIRE(comparisons == 1);
  CAPTURE(side.Nr0());
  for (int order : {2, 3})
    {
      CAPTURE(order);
      Mesh mesh;
      LoadCurvedPrism(mesh, topology, topology.GetFace(side), order, (order - 1) * (order - 1));
      auto& mapping = mesh.GetCurvedElements();
      Point<3> linear_center, curved_center;
      const Point<2> midpoint(0.5, 0.5);
      linear.GetCurvedElements().CalcSurfaceTransformation(midpoint, side, linear_center);
      mapping.CalcSurfaceTransformation(midpoint, side, curved_center);
      REQUIRE(Dist(linear_center, curved_center) > 1e-4);
      for (double t : {0.25, 0.5, 0.75})
        {
          CAPTURE(t);
          const Point<3> ref(0, 0, t);
          Point<3> expected, actual;
          linear.GetCurvedElements().CalcElementTransformation(ref, element, expected);
          mapping.CalcElementTransformation(ref, element, actual);
          CHECK(Dist(actual, expected) < 1e-12);
        }
    }
}
