#include <catch2/catch.hpp>
#include <meshing.hpp>
#include <sstream>

using namespace netgen;

TEST_CASE("Mesh archive retains small curved coefficients")
{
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
1 0 0 2.345678901234567e-21
0
3 f t
endmesh
)");
  Mesh mesh;
  mesh.Load(input);
  const auto face = SurfaceElementIndex::FromNr0(0);
  const Point<2> sample(0.2, 0.3);
  Point<3> before, after;
  mesh.GetCurvedElements().CalcSurfaceTransformation(sample, face, before);
  REQUIRE(before(2) != 0.0);

  std::ostringstream saved;
  mesh.Save(saved);
  std::istringstream saved_input(saved.str());
  Mesh restored;
  restored.Load(saved_input);
  restored.GetCurvedElements().CalcSurfaceTransformation(sample, face, after);
  CHECK(after(2) == before(2));
}
