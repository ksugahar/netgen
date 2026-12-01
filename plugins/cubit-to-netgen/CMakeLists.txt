cmake_minimum_required(VERSION 3.20)
project(cubit_to_netgen LANGUAGES CXX)

option(NETGEN_CURVING_PYMODULE "Build the geometric refit example module" OFF)

if(NETGEN_CURVING_PYMODULE)
  find_package(Netgen REQUIRED CONFIG)
  add_library(netgen_curving STATIC netgen_curving/geometric_refit.cpp)
  set_target_properties(netgen_curving PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_link_libraries(netgen_curving PUBLIC nglib ngcore)
  target_compile_features(netgen_curving PUBLIC cxx_std_17)
endif()

if(NETGEN_CURVING_PYMODULE)
  find_package(Python3 REQUIRED COMPONENTS Interpreter Development.Module)
  Python3_add_library(_netgen_curving MODULE WITH_SOABI netgen_curving/python_module.cpp)
  target_link_libraries(_netgen_curving PRIVATE netgen_curving)
endif()
