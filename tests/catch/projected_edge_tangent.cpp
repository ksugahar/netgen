#include <catch2/catch.hpp>
#include <meshing.hpp>
#include <csg.hpp>
#include <geometry2d.hpp>
#include <sstream>

using namespace netgen;

class TestEdge : public GeometryEdge
{
public:
  using GeometryEdge::GeometryEdge;
  double GetLength () const override { return 1; }
  Point<3> GetCenter () const override { return GetPoint(0.5); }
  Point<3> GetPoint (double t) const override { return Point<3>(t, t * t, 0); }
  double CalcStep (double, double) const override { return 1; }
  void ProjectPoint (Point<3>& p, EdgePointGeomInfo* info) const override
  {
    info->dist = p(0);
    p = GetPoint(info->dist);
  }
  Vec<3> GetTangent (double t) const override { return Vec<3>(1, 2 * t, 0); }
};

class TestGeometry : public NetgenGeometry
{
public:
  TestGeometry ()
  {
    edges.Append(std::make_unique<TestEdge>(start, end));
  }
private:
  struct Vertex : GeometryVertex
  {
    Point<3> GetPoint () const override { return Point<3>(0, 0, 0); }
  };
  Vertex start, end;
};

TEST_CASE("Edge tangent uses the projected parameter")
{
  TestGeometry geometry;
  EdgePointGeomInfo info;
  info.dist = 0.75;
  const auto tangent = geometry.GetTangent(Point<3>(0.25, 0, 0), 9, 10, info, 1);
  CHECK(tangent(0) == 1);
  CHECK(tangent(1) == 0.5);
  CHECK(tangent(2) == 0);
  CHECK(info.dist == 0.75);
  CHECK_THROWS_AS(geometry.GetTangent(Point<3>(0.25, 0, 0), 9, 10, info, 2), Exception);
  CHECK_THROWS_AS(geometry.GetTangent(Point<3>(0.25, 0, 0), 9, 10, info), Exception);
}
TEST_CASE("CSG tangent uses the two face normals")
{
  std::istringstream planes("csgsurfaces 2 plane 6 0 0 0 1 0 0 plane 6 0 0 0 0 1 0");
  CSGeometry geometry;
  geometry.LoadSurfaces(planes);
  const auto tangent = geometry.GetTangent(Point<3>(0, 0, 0), 0, 1, EdgePointGeomInfo(), -1);
  CHECK(tangent(0) == 0);
  CHECK(tangent(1) == 0);
  CHECK(tangent(2) == 1);
}

TEST_CASE("Spline geometry tangent uses its stored parameter")
{
  SplineGeometry2d geometry;
  geometry.AppendSegment(new LineSeg<2>(GeomPoint<2>(Point<2>(0, 0)),
                                        GeomPoint<2>(Point<2>(1, 0))));
  EdgePointGeomInfo info;
  info.dist = 0.5;
  const auto tangent = geometry.GetTangent(Point<3>(0.5, 0, 0), 0, 0, info, 1);
  CHECK(tangent(0) == 1);
  CHECK(tangent(1) == 0);
  CHECK(tangent(2) == 0);
}
