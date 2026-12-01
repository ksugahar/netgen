#pragma once
// Copy curved edge/face coefficients across periodic seams.
#include <array>
#include <vector>

#include <mydefs.hpp>

namespace netgen
{
class Mesh;
}

namespace netgen_curving
{

struct PeriodicTransfer
{
  bool face;
  int master, slave, mode, sign; // 0-based topology edge/face numbers
  std::array<double, 3> original, expected;
};

// master[i] and slave[i] are triangles given by 1-based point numbers, with
// slave[i][k] the periodic image of master[i][k].  Copies every slave edge and
// face coefficient from its master. Odd edge modes follow the edge direction.
// Triangle modes are transformed to the slave vertex order. On any
// failure the coefficients are restored before the exception propagates.
DLL_HEADER std::vector<PeriodicTransfer> copy_periodic_coefficients (
  netgen::Mesh& mesh,
  const std::vector<std::array<int, 3>>& master,
  const std::vector<std::array<int, 3>>& slave);

} // namespace netgen_curving
