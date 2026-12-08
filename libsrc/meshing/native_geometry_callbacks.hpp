// SPDX-License-Identifier: LGPL-2.1-only
#pragma once
#include <functional>
#include <memory>
#include <tuple>
namespace netgen
{
using CallbackVector3 = std::tuple<double,double,double>;
struct NativeCadCallbacks {
    std::shared_ptr<void> owner;
    std::function<std::tuple<double,double,double,double,double>(int,double,double,double,double,double,bool)> project;
    std::function<CallbackVector3(int,double,double,double)> normal;
    std::function<CallbackVector3(int,int,int,double,double,double)> tangent, edge;
    std::function<CallbackVector3(int,int,int,double,double,double,double,double,double,double)> between;
};
inline constexpr char NativeCadCapsuleName[] = "netgen.NativeCadCallbacks.v1.msvc144.release";
}
