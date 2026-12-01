#include <meshing.hpp>
#include "curved_pyramid_legacy.hpp"

namespace netgen
{
  void CurvedPyramidTraceTest::LegacyMapping(const CurvedElements & curved,
                                           ElementIndex element, const Point<3> & ref,
                                           Point<3> & mapped, Mat<3,3> & jacobian)
  {
    CurvedElements::ElementInfo info;
    curved.SetupElementInfo(element, info);
    Array<Vec<3>> coefficients(info.ndof);
    curved.GetCoefficients(info, &coefficients[0]);
    MatrixFixWidth<3,double> gradients(info.ndof);
    Array<double> shapes(info.ndof);
    curved.CalcElementDShapes(info, ref, gradients);
    curved.CalcElementShapes(info, ref, TFlatVector<double>(info.ndof, &shapes[0]));

    mapped = Point<3>(0., 0., 0.);
    jacobian = 0.;
    for (int n = 0; n < info.ndof; n++)
      for (int i = 0; i < 3; i++)
        {
          mapped(i) += coefficients[n](i) * shapes[n];
          for (int k = 0; k < 3; k++)
            jacobian(i,k) += coefficients[n](i) * gradients(n,k);
        }
  }
}
