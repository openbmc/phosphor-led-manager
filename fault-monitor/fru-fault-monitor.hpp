#pragma once

#include "config.h"

#include <sdbusplus/bus.hpp>
#include <sdbusplus/server.hpp>

#include <string>
#include <unordered_map>

namespace phosphor
{
namespace led
{
namespace fru
{
namespace fault
{
namespace monitor
{

/** @brief Assert or deassert an LED based on the input FRU
 *  @param[in] bus       -  The Dbus bus object
 *  @param[in] path      -  Inventory path of the FRU
 *  @param[in] assert    -  Assert if true deassert if false
 */
void action(sdbusplus::bus_t& bus, const sdbusplus::object_path& path,
            bool assert);

/** @class Remove
 *  @brief Implementation of LED handling after resolution of FRU fault
 *  @details Implement methods for watching the resolution of FRU faults
 *  and deasserting corresponding LED.
 */
class Remove
{
  public:
    Remove() = delete;
    ~Remove() = default;
    Remove(const Remove&) = delete;
    Remove& operator=(const Remove&) = delete;
    Remove(Remove&&) = default;
    Remove& operator=(Remove&&) = default;

    /** @brief constructs Remove
     *  @param[in] bus  -  The Dbus bus object
     *  @param[in] path -  Inventory path to fru
     */
    Remove(sdbusplus::bus_t& bus, const sdbusplus::object_path& path) :
        inventoryPath(path),
        matchRemoved(bus, match(path),
                     [this](sdbusplus::message_t& m) { removed(m); })
    {
        // Do nothing
    }

  private:
    /** @brief inventory path of the FRU */
    sdbusplus::object_path inventoryPath;

    /** @brief sdbusplus signal matches for fault removed */
    sdbusplus::match matchRemoved;

    /** @brief Callback function for fru fault created
     *  @param[in] msg       - Data associated with subscribed signal
     */
    void removed(sdbusplus::message_t& msg);

    /** @brief function to create fault remove match for a fru
     *  @param[in] path  - Inventory path of the faulty unit.
     */
    static auto match(const sdbusplus::object_path& path) -> std::string
    {
        namespace MatchRules = sdbusplus::match_rules;

        auto watchedPath = path / CALLOUT_REV_ASSOCIATION;

        std::string matchStmt = MatchRules::interfacesRemoved() +
                                MatchRules::argNpath(0, watchedPath.string());

        return matchStmt;
    }
};

/** @class Add
 *  @brief Implementation of LED handling during FRU fault
 *  @details This implements methods for watching for a FRU fault
 *  being logged to assert the corresponding LED
 */
class Add
{
  public:
    Add() = delete;
    ~Add() = default;
    Add(const Add&) = delete;
    Add& operator=(const Add&) = delete;
    Add(Add&&) = default;
    Add& operator=(Add&&) = default;

    /** @brief constructs Add a watch for FRU faults.
     *  @param[in] bus -  The Dbus bus object
     */
    explicit Add(sdbusplus::bus_t& bus) :
        matchCreated(bus,
                     sdbusplus::match_rules::interfacesAdded() +
                         sdbusplus::match_rules::path_namespace(
                             "/xyz/openbmc_project/logging"),
                     [this](sdbusplus::message_t& m) { created(m); })
    {
        processExistingCallouts(bus);
    }

  private:
    /** @brief sdbusplus signal match for fault created */
    sdbusplus::match matchCreated;

    /** @brief Removal watches keyed by inventory path, at most one per FRU
     */
    std::unordered_map<sdbusplus::object_path, std::unique_ptr<Remove>>
        removeWatches;

    /** @brief Callback function for fru fault created
     *  @param[in] msg       - Data associated with subscribed signal
     */
    void created(sdbusplus::message_t& msg);

    /** @brief This function process all callouts at application start
     *  @param[in] bus - The Dbus bus object
     */
    void processExistingCallouts(sdbusplus::bus_t& bus);

    /** @brief Watch the fault association of a FRU and assert its LED group
     *
     *  @param[in] bus  - The D-Bus object
     *  @param[in] path - Inventory path of the faulty unit
     */
    void watch(sdbusplus::bus_t& bus, const sdbusplus::object_path& path);
};
} // namespace monitor
} // namespace fault
} // namespace fru
} // namespace led
} // namespace phosphor
