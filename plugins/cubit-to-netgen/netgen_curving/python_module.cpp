// _netgen_curving: Python access to netgen_curving/ for the regression tests.
// Takes netgen.meshing.Mesh objects; built against the same Netgen SDK (and its
// bundled pybind11) as the netgen package loaded at run time.
#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include "geometric_refit.hpp"
#include "../callbackgeom.hpp"
#include <cmath>

namespace py = pybind11;
namespace nc = netgen_curving;

static auto project_unit_sphere(double x, double y, double z)
{
  const double radius = std::hypot(x, y, z);
  if (!(radius > 0))
    throw std::invalid_argument("Sphere projection is undefined at the origin");
  return std::make_tuple(x/radius, y/radius, z/radius);
}

PYBIND11_MODULE(_netgen_curving, m)
{
  py::module_::import("netgen.meshing");   // registers netgen::Mesh
  m.doc() = "Geometric refitting of curved Netgen meshes";

  m.def("bind_unit_sphere", [](netgen::Mesh & mesh)
  {
    // The repro mesh has one analytic spherical face and its meridian seam.
    for (auto & face : mesh.Regions<2>())
      face.SetSurfNr(0);
    for (auto & edge : mesh.Regions<1>())
      {
        edge.SetSurfNr(0, 0);
        edge.SetSurfNr(1, 0);
      }
    auto project = [](int, double x, double y, double z, double, double, bool)
    {
      auto [xp, yp, zp] = project_unit_sphere(x, y, z);
      return std::make_tuple(xp, yp, zp, 0.0, 0.0);
    };
    auto normal = [](int, double x, double y, double z)
    { return project_unit_sphere(x, y, z); };
    auto tangent = [](int, int, int, double x, double, double z)
    { return std::make_tuple(z, 0.0, -x); };
    auto seam = [](int, int, int, double x, double, double z)
    { return project_unit_sphere(x, 0.0, z); };
    mesh.SetGeometry(std::make_shared<netgen::CallbackGeometry>(
        project, normal, 1, tangent, seam));
  }, py::arg("mesh"), "Bind the analytic surface and seam of the sphere repro.");

  m.def("geometric_refit", [](netgen::Mesh & mesh)
        {
          const nc::RefitStats st = nc::geometric_refit(mesh);   // GIL held, as in the fork binding
          py::dict d;
          d["edges_tried"] = st.edges_tried; d["edges_accepted"] = st.edges_accepted;
          d["edges_failed"] = st.edges_failed; d["edges_rejected_distortion"] = st.edges_rejected_distortion;
          d["faces_tried"] = st.faces_tried; d["faces_accepted"] = st.faces_accepted;
          d["faces_failed"] = st.faces_failed; d["faces_rejected_distortion"] = st.faces_rejected_distortion;
          d["edge_dist_before"] = st.edge_dist_before; d["edge_dist_after"] = st.edge_dist_after;
          d["face_dist_before"] = st.face_dist_before; d["face_dist_after"] = st.face_dist_after;
          return d;
        }, py::arg("mesh"),
        "Refit curved-element coefficients of order >= 3 to the mesh geometry; "
        "call after Curve(order). Returns statistics.");

}
