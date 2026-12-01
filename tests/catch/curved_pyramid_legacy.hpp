#pragma once

namespace netgen
{
  struct CurvedPyramidTraceTest
  {
    static DLL_HEADER void LegacyMapping(const CurvedElements & curved,
                                         ElementIndex element, const Point<3> & ref,
                                         Point<3> & mapped, Mat<3,3> & jacobian);
  };
}
