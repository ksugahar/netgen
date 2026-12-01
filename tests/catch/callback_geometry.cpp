#include <catch2/catch.hpp>
#include <meshing/callbackgeom.hpp>

using namespace netgen;

TEST_CASE("Callback geometry forwards surface and edge queries")
{
  int global_queries = 0, hinted_queries = 0;
  CallbackGeometry geometry(
    [&] (int surface, double x, double y, double, double u, double v, bool hinted) {
      CHECK(surface == 2);
      if (hinted)
        {
          ++hinted_queries;
          CHECK(u == 0);
          CHECK(v == 0);
        }
      else
        ++global_queries;
      return std::make_tuple(x, y, 0., x, y);
    },
    [] (int, double, double, double) { return std::make_tuple(0., 0., 1.); },
    1,
    [] (int edge, int first, int second, double, double, double) {
      CHECK(edge == 7);
      CHECK(first == 2);
      CHECK(second == 3);
      return std::make_tuple(1., 0., 0.);
    },
    [] (int edge, int first, int second, double x, double, double) {
      CHECK(edge == 7);
      CHECK(first == 2);
      CHECK(second == 3);
      return std::make_tuple(x, 0., 0.);
    },
    [] (int edge, int first, int second, double x, double, double, double end, double, double, double fraction) {
      CHECK(edge == 7);
      CHECK(first == 2);
      CHECK(second == 3);
      return std::make_tuple(x + fraction * (end - x), 0., 0.);
    });

  Point<3> point(1., 2., 3.);
  auto projected = geometry.ProjectPoint(2, point);
  CHECK(projected.u == 1.);
  CHECK(projected.v == 2.);
  CHECK(point(2) == 0.);

  PointGeomInfo hint;
  hint.u = hint.v = 0.;
  REQUIRE(geometry.ProjectPointGI(2, point, hint));
  CHECK(hinted_queries == 1);

  EdgePointGeomInfo info;
  geometry.ProjectPointEdge(2, 3, point, &info, 7);
  CHECK(point(1) == 0.);
  CHECK(info.gi.u == 1.);
  CHECK(geometry.GetTangent(point, 2, 3, info, 7)(0) == 1.);
  EdgePointGeomInfo first, second;
  first.dist = 0.;
  second.dist = 1.;
  geometry.PointBetweenEdge(point, Point<3>(5., 0., 0.), 0.25, 2, 3, first, second, point, info, 7);
  CHECK(point(0) == 2.);
  CHECK(info.dist == 0.25);
  CHECK(global_queries == 3);
}