#include <catch2/catch.hpp>
#include <meshing.hpp>
#include <meshing/callbackgeom.hpp>
#include <meshing/geometric_refit.hpp>
#include <sstream>

using namespace netgen;

TEST_CASE("High-order refit recovers a planar tetrahedron face")
{
  std::istringstream input(R"(mesh3d
dimension
3
surfaceelements
1
1 1 1 0 3 1 2 3
volumeelements
1
1 4 1 2 3 4
points
4
0 0 0
1 0 0
0 1 0
0 0 1
curvedelements
6 3 3 1 1 1 1
4 3 1 1 1
7 0 2 4 6 6 6 6
5 0 1 1 1 1
6
0 0 0
0 0 0
0 0 0
0 0 0
0 0 0
0 0 0
1 0 0 0
0
3 f t
endmesh
)");
  Mesh mesh;
  mesh.Load(input);
  auto project = [] (int, double x, double y, double, double, double, bool) { return std::make_tuple(x, y, 0., x, y); };
  auto normal = [] (int, double, double, double) { return std::make_tuple(0., 0., 1.); };
  mesh.SetGeometry(std::make_shared<CallbackGeometry>(project, normal, 1));
  auto& curved = mesh.GetCurvedElements();
  const auto surface = SurfaceElementIndex::FromNr0(0);
  const auto element = ElementIndex::FromNr0(0);
  auto face = curved.GetFaceCoefficients(mesh.GetTopology().GetFace(surface));
  REQUIRE(face.Size() == 1);
  face[0](2) = 0.1;

  const Point<2> sample(0.25, 0.25);
  Point<3> before, after;
  curved.CalcSurfaceTransformation(sample, surface, before);
  REQUIRE(std::abs(before(2)) > 1e-4);

  const auto determinant = [] (const Mat<3, 3>& jac) {
    const Vec<3> x(jac(0, 0), jac(1, 0), jac(2, 0));
    const Vec<3> y(jac(0, 1), jac(1, 1), jac(2, 1));
    const Vec<3> z(jac(0, 2), jac(1, 2), jac(2, 2));
    return x * Cross(y, z);
  };
  Mat<3, 3> jacobian_before, jacobian_after;
  const Point<3> interior(0.25, 0.25, 0.25);
  curved.CalcElementTransformation(interior, element, jacobian_before);
  REQUIRE(std::abs(determinant(jacobian_before)) > 0.5);

  const auto stats = netgen_curving::geometric_refit(mesh);

  CAPTURE(stats.faces_failed, stats.faces_rejected_distortion);
  REQUIRE(stats.faces_tried == 1);
  REQUIRE(stats.faces_accepted == 1);
  curved.CalcSurfaceTransformation(sample, surface, after);
  CHECK(std::abs(after(2)) < 1e-8);
  curved.CalcElementTransformation(interior, element, jacobian_after);
  CHECK(determinant(jacobian_after) * determinant(jacobian_before) > 0.);
  CHECK(std::abs(determinant(jacobian_after)) == Approx(1.));
}
