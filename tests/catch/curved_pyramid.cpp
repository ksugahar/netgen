#include <catch2/catch.hpp>
#include <meshing.hpp>
#include <core/archive.hpp>
#include <nginterface_v2.hpp>
#include <sstream>
#include "curved_pyramid_legacy.hpp"

using namespace netgen;

static void CheckCurvedPyramidTrace(bool legacy)
{
  // The physical and reference vertices agree. Global point numbers are scrambled.
  const std::string fixture = R"(mesh3d
dimension
3
surfaceelements
5
1 1 1 0 3 3 5 2
1 1 1 0 3 5 1 2
1 1 1 0 3 1 4 2
1 1 1 0 3 4 3 2
1 1 1 0 4 3 4 1 5
volumeelements
1
1 5 3 5 1 4 2
points
5
1 1 0
0 0 1
0 0 0
0 1 0
1 0 0
)";
  std::istringstream input(fixture + "endmesh\n");
  Mesh linear;
  linear.Load(input);
  const auto& topology = linear.GetTopology();
  const int ne = topology.GetNEdges(), nf = topology.GetNFaces();
  REQUIRE(nf == 5);
  const auto element = ElementIndex::FromNr0(0);
  for (int order : {2, 3, 5})
    {
      CAPTURE(order);
      std::ostringstream archive;
      archive << "curvedelements\n"
              << ne;
      for (int i = 0; i < ne; i++)
        archive << " 1";
      archive << '\n'
              << nf;
      Array<int> offsets;
      offsets.Append(0);
      for (int i = 0; i < nf; i++)
        {
          const auto face = FaceIndex::FromNr0(i);
          const bool quad = topology.GetFaceVertices(face).Size() == 4;
          const int count = quad ? (order - 1) * (order - 1) : (order - 1) * (order - 2) / 2;
          archive << ' ' << (count ? order : 1);
          offsets.Append(offsets.Last() + count);
        }
      archive << '\n'
              << ne + 1;
      for (int i = 0; i <= ne; i++)
        archive << " 0";
      archive << '\n'
              << offsets.Size();
      for (int offset : offsets)
        archive << ' ' << offset;
      archive << "\n0\n"
              << offsets.Last();
      for (int i = 0; i < offsets.Last(); i++)
        archive << ' ' << 0.0007 * (i + 1) << ' ' << 0.0005 * (i + 2) << ' ' << 0.001 * (i + 3);
      archive << "\n0\n"
              << order << " f t\nendmesh\n";
      std::istringstream curved_input(fixture + archive.str());
      auto mesh = std::make_shared<Mesh>();
      mesh->Load(curved_input);
      auto& curved = mesh->GetCurvedElements();
      const Ngx_Mesh batch_mapping(mesh);

      for (int f = 0; f < 5; f++)
        {
          CAPTURE(f);
          const auto surface = SurfaceElementIndex::FromNr0(f);
          const auto& face = (*mesh)[surface];
          const bool triangle = face.GetNP() == 3;
          const Point<3> origin = mesh->Point(face[triangle ? 2 : 0]);
          const Vec<3> du = mesh->Point(face[triangle ? 0 : 1]) - origin;
          const Vec<3> dv = mesh->Point(face[triangle ? 1 : 3]) - origin;
          const Vec<3> tangents[] = {du, dv};
          double bulge = 0;
          for (const auto& uv : {Point<2>(0.2, 0.3), Point<2>(0.4, 0.13), Point<2>(0.12, 0.65)})
            {
              CAPTURE(uv);
              Point<3> ref = origin + uv(0) * du + uv(1) * dv;
              Point<3> volume, trace;
              Mat<3, 3> volume_jac;
              Mat<3, 2> trace_jac;
              curved.CalcElementTransformation(ref, element, volume, volume_jac);
              curved.CalcSurfaceTransformation(uv, surface, trace, trace_jac);
              bulge = std::max(bulge, Dist(trace, ref));
              if (legacy)
                {
                  Point<3> mapped;
                  Mat<3,3> jacobian;
                  CurvedPyramidTraceTest::LegacyMapping(curved, element, ref, mapped, jacobian);
                  CHECK(Dist(mapped, trace) < 1e-12);
                  constexpr double step = 1e-5;
                  for (int k = 0; k < 3; k++)
                    {
                      CAPTURE(k);
                      auto plus = ref, minus = ref;
                      plus(k) += step;
                      minus(k) -= step;
                      Point<3> xplus, xminus;
                      curved.CalcElementTransformation(plus, element, xplus);
                      curved.CalcElementTransformation(minus, element, xminus);
                      for (int i = 0; i < 3; i++)
                        {
                          CAPTURE(i);
                          CHECK(std::abs(jacobian(i,k) - (xplus(i)-xminus(i))/(2*step)) < 1e-8);
                        }
                    }
                  for (int j = 0; j < 2; j++)
                    for (int i = 0; i < 3; i++)
                      {
                        CAPTURE(i, j);
                        double tangent = 0;
                        for (int k = 0; k < 3; k++)
                          tangent += jacobian(i,k) * tangents[j](k);
                        CHECK(std::abs(tangent - trace_jac(i,j)) < 1e-12);
                      }
                  continue;
                }
              CHECK(Dist(volume, trace) < 1e-12);
              const double x[] = {ref(0), ref(1), ref(2)};
              double batch[3], jac[9], hess[27];
              batch_mapping.MultiElementTransformation<3, 3>(element.Nr0(), 1, x, 3, batch, 3, jac, 9);
              batch_mapping.MultiElementHesse<3, 3>(element.Nr0(), 1, x, 3, hess, 27);
              const double y[] = {uv(0), uv(1)};
              double surface_hess[12];
              batch_mapping.MultiElementHesse<2, 3>(surface.Nr0(), 1, y, 2, surface_hess, 12);
              for (int i = 0; i < 3; i++)
                {
                  CAPTURE(i);
                  CHECK(std::abs(batch[i] - trace(i)) < 1e-12);
                  for (int j = 0; j < 2; j++)
                    {
                      CAPTURE(j);
                      double scalar = 0, batched = 0;
                      for (int k = 0; k < 3; k++)
                        {
                          scalar += volume_jac(i, k) * tangents[j](k);
                          batched += jac[3 * i + k] * tangents[j](k);
                        }
                      CHECK(std::abs(scalar - trace_jac(i, j)) < 1e-12);
                      CHECK(std::abs(batched - trace_jac(i, j)) < 1e-12);
                      for (int d = 0; d < 2; d++)
                        {
                          CAPTURE(d);
                          double second = 0;
                          for (int k = 0; k < 3; k++)
                            for (int l = 0; l < 3; l++)
                              second += hess[9 * i + 3 * k + l] * tangents[j](k) * tangents[d](l);
                          CHECK(std::abs(second - surface_hess[4 * i + 2 * j + d]) < 1e-12);
                        }
                    }
                }
            }
          if (!triangle || order > 2)
            CHECK(bulge > 1e-4);
        }
    }
}

TEST_CASE("Curved pyramid volume agrees with each surface trace")
{
  CheckCurvedPyramidTrace(false);
}

TEST_CASE("Legacy curved pyramid shapes and derivatives agree with independent mappings", "[pyramid-legacy]")
{
  CheckCurvedPyramidTrace(true);
}

namespace
{
  std::string ElementFixture(const char * section, int nodes)
  {
    std::ostringstream vol;
    vol << "mesh3d\ndimension\n3\n" << section << "\n1\n";
    vol << (std::string(section) == "surfaceelements" ? "1 1 1 0 " : "1 ") << nodes;
    for (int i = 1; i <= nodes; ++i)
      vol << ' ' << i;
    vol << "\npoints\n" << nodes << '\n';
    const double points[][3] = {{1,0,0}, {0,1,0}, {0,0,1}, {0,0,0}};
    for (int i = 0; i < nodes; ++i)
      vol << points[i%4][0] << ' ' << points[i%4][1] << ' ' << points[i%4][2] << '\n';
    return vol.str();
  }

  void LoadText(Mesh & mesh, const std::string & data)
  {
    std::istringstream input(data + "endmesh\n");
    mesh.Load(input);
  }

  std::string CurvedData(const Mesh & mesh, bool rational, int edge_slots,
                         bool has_weights = true)
  {
    const auto & top = mesh.GetTopology();
    const int ne = top.GetNEdges(), nf = top.GetNFaces();
    std::ostringstream out;
    auto array = [&](int n, auto value)
      {
        out << n;
        for (int i = 0; i < n; ++i)
          out << ' ' << value(i);
        out << '\n';
      };
    out << "curvedelements\n";
    array(ne, [&](int) { return 1 + edge_slots; });
    array(nf, [](int) { return 1; });
    array(ne+1, [&](int i) { return i * edge_slots; });
    array(nf+1, [](int) { return 0; });
    out << ne * edge_slots;
    if (edge_slots)
      for (auto edge : T_Range<EdgeIndex>(ne))
        {
          auto [a, b] = top.GetEdgeVertices(edge);
          for (int j = 0; j < edge_slots; ++j)
            {
              if (rational)
                for (int k = 0; k < 3; ++k)
                  out << ' ' << (mesh[a](k) + mesh[b](k))/2 + (k == 2 ? 0.375 : 0);
              else
                out << " 0 0 0.25";
            }
        }
    out << "\n0\n";
    array(rational && has_weights ? ne : 0, [](int) { return 2; });
    out << "2 " << (rational ? 't' : 'f') << " t\n";
    return out.str();
  }
}

TEST_CASE("Rational curved metadata rejects unsupported element types", "[rational]")
{
  const char * section = "volumeelements";
  const char * name = nullptr;
  int nodes;
  SECTION("volumes")
    {
      auto example = GENERATE(table<int, const char *>({
        {5, "PYRAMID"}, {6, "PRISM"}, {7, "HEX7"}, {8, "HEX"},
        {10, "TET10"}, {12, "PRISM12"}, {13, "PYRAMID13"},
        {15, "PRISM15"}, {20, "HEX20"}
      }));
      std::tie(nodes, name) = example;
    }
  SECTION("surfaces")
    {
      auto example = GENERATE(table<int, const char *>({
        {4, "QUAD"}, {6, "TRIG6"}, {8, "QUAD8"}
      }));
      std::tie(nodes, name) = example;
      section = "surfaceelements";
    }
  if (!name) return;
  CAPTURE(name);
  const auto fixture = ElementFixture(section, nodes);
  Mesh linear;
  LoadText(linear, fixture);
  Mesh curved;
  const auto expected = "Unsupported rational " + std::string(name) +
    " element type or coefficient layout (order 2)";
  CHECK_THROWS_WITH(LoadText(curved, fixture + CurvedData(linear, true, 1)), expected);
  CHECK_THROWS_WITH(linear.GetCurvedElements().BuildCurvedElements(nullptr, 2, true), expected);
}

TEST_CASE("Rational curved elements require one weighted control point per edge", "[rational]")
{
  const bool volume = GENERATE(false, true);
  const auto layout = GENERATE(table<int, bool>({{0, true}, {2, true}, {1, false}}));
  const auto [slots, has_weights] = layout;
  const auto fixture = volume ? ElementFixture("volumeelements", 4)
                              : ElementFixture("surfaceelements", 3);
  Mesh linear, curved;
  LoadText(linear, fixture);
  CHECK_THROWS_WITH(LoadText(curved, fixture + CurvedData(linear, true, slots, has_weights)),
    Catch::Matchers::Contains(volume ? "rational TET" : "rational TRIG"));
}

TEST_CASE("Rational tetrahedron and triangle preserve their weighted midpoint", "[rational]")
{
  const bool volume = GENERATE(false, true);
  const auto fixture = volume ? ElementFixture("volumeelements", 4)
                              : ElementFixture("surfaceelements", 3);
  Mesh linear, curved;
  LoadText(linear, fixture);
  LoadText(curved, fixture + CurvedData(linear, true, 1));
  Point<3> p;
  if (volume)
    curved.GetCurvedElements().CalcElementTransformation(
      Point<3>(0.5, 0.5, 0), ElementIndex::FromNr0(0), p);
  else
    curved.GetCurvedElements().CalcSurfaceTransformation(
      Point<2>(0.5, 0.5), SurfaceElementIndex::FromNr0(0), p);
  // At this edge midpoint, the weighted control point contributes 2/3.
  CHECK(p(0) == Approx(0.5));
  CHECK(p(1) == Approx(0.5));
  CHECK(p(2) == Approx(0.25));
}

TEST_CASE("Rational build validates the HP coarse mesh", "[rational]")
{
  Mesh fine;
  LoadText(fine, ElementFixture("volumeelements", 4));
  fine.coarsemesh = std::make_unique<Mesh>();
  LoadText(*fine.coarsemesh, ElementFixture("volumeelements", 5));
  CHECK_THROWS_WITH(fine.GetCurvedElements().BuildCurvedElements(nullptr, 2, true),
                    Catch::Matchers::Contains("rational PYRAMID"));
  CHECK_FALSE(fine.GetCurvedElements().IsRational());
}

TEST_CASE("A binary archive rejects a rational mesh with an incompatible added volume", "[rational]")
{
  const auto fixture = ElementFixture("volumeelements", 4);
  Mesh linear, curved;
  LoadText(linear, fixture);
  LoadText(curved, fixture + CurvedData(linear, true, 1));
  Element pyramid(PYRAMID);
  for (int j = 0; j < 4; ++j)
    pyramid[j] = PointIndex::FromNr1(j+1);
  pyramid[4] = curved.AddPoint(Point<3>(1, 1, 1));
  pyramid.SetIndex(VolumeRegionIndex::FromNr1(1));
  curved.AddVolumeElement(pyramid);
  curved.UpdateTopology();

  auto stream = std::make_shared<std::stringstream>();
  ngcore::BinaryOutArchive out(stream);
  curved.DoArchive(out);
  out.FlushBuffer();
  ngcore::BinaryInArchive in(stream);
  Mesh loaded;
  CHECK_THROWS_WITH(loaded.DoArchive(in), Catch::Matchers::Contains("Unsupported rational"));
}

TEST_CASE("Segment mapping preserves its quadratic polynomial on a rational mesh", "[rational]")
{
  const std::string fixture =
    "mesh3d\ndimension\n3\nedgesegments\n1\n1 0 1 2\npoints\n2\n1 0 0\n0 0 0\n";
  Mesh curved;
  LoadText(curved, fixture + "curvedelements\n1 2\n0\n2 0 1\n1 0\n1 0 0 -0.5\n0\n1 2\n2 t t\n");
  Point<3> p;
  curved.GetCurvedElements().CalcSegmentTransformation(0.25, SegmentIndex::FromNr0(0), p);
  CHECK(p(0) == Approx(0.25));
  CHECK(p(1) == Approx(0));
  CHECK(p(2) == Approx(0.1875));
}

TEST_CASE("Non-rational curved prism and hex preserve the quadratic edge displacement")
{
  const auto type = GENERATE(PRISM, HEX);
  const int n = MeshTopology::GetNPoints(type);
  const auto * vertices = MeshTopology::GetVertices(type);
  std::ostringstream fixture;
  fixture << "mesh3d\ndimension\n3\nvolumeelements\n1\n1 " << n;
  for (int i = 1; i <= n; ++i)
    fixture << ' ' << i;
  fixture << "\npoints\n" << n << '\n';
  for (int i = 0; i < n; ++i)
    fixture << vertices[i](0) << ' ' << vertices[i](1) << ' ' << vertices[i](2) << '\n';
  Mesh linear, curved;
  LoadText(linear, fixture.str());
  LoadText(curved, fixture.str() + CurvedData(linear, false, 1));
  // Only the selected edge has a nonzero quadratic shape at its midpoint.
  auto edge = MeshTopology::GetEdges(type)[0];
  Point<3> midpoint, mapped;
  for (int k = 0; k < 3; ++k)
    midpoint(k) = (vertices[edge[0]](k) + vertices[edge[1]](k))/2;
  curved.GetCurvedElements().CalcElementTransformation(midpoint, ElementIndex::FromNr0(0), mapped);
  CHECK(mapped(0) == Approx(midpoint(0)));
  CHECK(mapped(1) == Approx(midpoint(1)));
  CHECK(mapped(2) == Approx(midpoint(2) - 0.125));
}

TEST_CASE("Rational build rejects the explicit QUAD6 surface type", "[rational]")
{
  Mesh mesh;
  LoadText(mesh, ElementFixture("surfaceelements", 6));
  const auto surface = SurfaceElementIndex::FromNr0(0);
  Element2d quad(QUAD6);
  quad.SetIndex(mesh[surface].GetIndex());
  for (int j = 0; j < quad.GetNP(); ++j)
    quad[j] = mesh[surface][j];
  mesh.SetSurfaceElement(surface, quad);
  CHECK_THROWS_WITH(mesh.GetCurvedElements().BuildCurvedElements(nullptr, 2, true),
                    Catch::Matchers::Contains("rational QUAD6"));
}
