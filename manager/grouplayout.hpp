#pragma once

#include "ledlayout.hpp"

#include <string>
#include <tuple>
#include <unordered_map>
#include <vector>

namespace phosphor
{
namespace led
{
/** @namespace Layout
 *  @brief Depicts the LED and their mappings and group actions
 */
namespace Layout
{

/** @brief A single Association.Definitions tuple: (forward, reverse, endpoint)
 */
using AssociationTuple = std::tuple<std::string, std::string, std::string>;

/** @brief Name of the Group and its properties
 */
struct GroupLayout
{
    int priority = 0;
    ActionSet actionSet;
    std::vector<AssociationTuple> associations = {};
};

struct CompareGroupLayout
{
    bool operator()(const Layout::GroupLayout* lhs,
                    const Layout::GroupLayout* rhs) const
    {
        return lhs->priority < rhs->priority;
    };
};

} // namespace Layout

using GroupMap = std::unordered_map<std::string, Layout::GroupLayout>;

} // namespace led
} // namespace phosphor
