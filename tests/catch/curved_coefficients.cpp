#include <catch2/catch.hpp>
#include <meshing.hpp>
#include <sstream>

using namespace netgen;

TEST_CASE("Curved coefficient views are bounded")
{
  // Single triangle of order three with one face and one edge mode.
  // Each storage offset row includes its terminal offset.
  std::istringstream input(R"(mesh3d
dimension
3
surfaceelements
1
1 1 1 0 3 1 2 3
points
3
0 0 0
1 0 0
0 1 0
curvedelements
3 3 1 1
1 3
4 0 2 2 2
2 0 1
2 0 0 0 0 0 0
1 0 0 0
0
3 f t
endmesh
)");
  Mesh mesh;
  mesh.Load(input);
  auto& curved = mesh.GetCurvedElements();
  const auto surface = SurfaceElementIndex::FromNr0(0);
  const Point<2> interior(0.2, 0.3);
  const Point<2> vertex(1, 0);
  Point<3> original, edge_curved, face_curved, fixed_vertex, moved_vertex;
  curved.CalcSurfaceTransformation(interior, surface, original);
  curved.CalcSurfaceTransformation(vertex, surface, fixed_vertex);

  auto edge = curved.GetEdgeCoefficients(EdgeIndex::FromNr0(0));
  auto empty = curved.GetEdgeCoefficients(EdgeIndex::FromNr0(1));
  auto face = curved.GetFaceCoefficients(FaceIndex::FromNr0(0));
  REQUIRE(edge.Size() == 2);
  REQUIRE(empty.Size() == 0);
  REQUIRE(face.Size() == 1);
  edge[0](2) = 0.1;
  curved.CalcSurfaceTransformation(interior, surface, edge_curved);
  face[0](2) = 0.2;
  curved.CalcSurfaceTransformation(interior, surface, face_curved);
  curved.CalcSurfaceTransformation(vertex, surface, moved_vertex);
  CHECK(std::abs(edge_curved(2) - original(2)) >= 1e-6);
  CHECK(std::abs(face_curved(2) - edge_curved(2)) >= 1e-6);
  CHECK(std::abs(moved_vertex(2) - fixed_vertex(2)) <= 1e-12);
  CHECK_THROWS_AS(curved.GetFaceCoefficients(FaceIndex::FromNr0(1)), Exception);
  CHECK_THROWS_AS(curved.GetEdgeCoefficients(EdgeIndex::FromNr0(3)), Exception);
}
