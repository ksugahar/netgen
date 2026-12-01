#include <pybind11/pybind11.h>
#include <pybind11/stl.h>

#include "CubitToNetgen.hpp"
#include "LiveVolMesh.hpp"

namespace py = pybind11;
namespace converter = cubit_to_netgen;

PYBIND11_MODULE(cubit_to_netgen, m)
{
  py::module_::import("netgen.meshing");
  py::class_<converter::NamedPeriodicContract>(m, "PeriodicIdentification")
    .def(py::init<>())
    .def_readwrite("name", &converter::NamedPeriodicContract::name)
    .def_readwrite("master_label", &converter::NamedPeriodicContract::master_label)
    .def_readwrite("slave_label", &converter::NamedPeriodicContract::slave_label)
    .def_readwrite("translation", &converter::NamedPeriodicContract::translation)
    .def_readwrite("matching_distance", &converter::NamedPeriodicContract::matching_distance)
    .def_readwrite("boundary_pairs", &converter::NamedPeriodicContract::boundary_pairs);
  m.def("build", [](int order, const converter::NamedPeriodicContract * periodic)
  {
    converter::Request request;
    request.order = order;
    if (periodic)
      {
        request.has_periodic = true;
        request.periodic = *periodic;
      }
    auto mesh = converter::build(request);
    if (!mesh)
      throw std::runtime_error("Cubit mesh conversion failed");
    return mesh;
  }, py::arg("order") = 2, py::arg("periodic") = py::none(),
    "Convert the current Cubit model to an in-memory Netgen mesh.");
  m.def("curve", &converter::recurve, py::arg("mesh"), py::arg("order"));
}
