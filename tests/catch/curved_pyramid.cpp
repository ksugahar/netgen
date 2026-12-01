#include <catch2/catch.hpp>
#include <meshing.hpp>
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
