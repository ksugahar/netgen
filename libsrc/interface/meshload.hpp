#ifndef NETGEN_MESHLOAD_HPP
#define NETGEN_MESHLOAD_HPP

#include <string>
#include <core/array.hpp>
#include <core/mpi_wrapper.hpp>

namespace netgen
{
  class Mesh;

  ngcore::Array<char> ReadNativeMesh(Mesh & mesh, const std::string & filename);
  void LoadMeshFile(const char * filename, ngcore::NgMPI_Comm comm);
}

#endif
