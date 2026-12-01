#pragma once
#include "NamedPeriodicIdentification.hpp"

namespace cubit_to_netgen {
struct Request
{
  int order = 2;
  bool has_periodic = false;
  NamedPeriodicContract periodic;
};

std::shared_ptr<netgen::Mesh> build(const Request & request);
}
