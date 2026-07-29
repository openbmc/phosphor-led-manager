#include "config.h"

#include "grouplayout.hpp"
#include "json-config.hpp"
#include "ledlayout.hpp"

#include <nlohmann/json.hpp>
#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/bus.hpp>
#include <sdbusplus/message/types.hpp>
#include <sdeventplus/event.hpp>

#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

using Json = nlohmann::json;

// Priority for a particular LED needs to stay SAME across all groups
using PriorityMap =
    std::unordered_map<std::string,
                       std::optional<phosphor::led::Layout::Action>>;

/** @brief Parse LED JSON file and output Json object
 *
 *  @param[in] path - path of LED JSON file
 *
 *  @return const Json - Json object
 */
Json readJson(const fs::path& path)
{
    if (!fs::exists(path) || fs::is_empty(path))
    {
        lg2::error("Incorrect File Path or empty file, FILE_PATH = {PATH}",
                   "PATH", path);
        throw std::runtime_error("Incorrect File Path or empty file");
    }

    try
    {
        std::ifstream jsonFile(path);
        return Json::parse(jsonFile);
    }
    catch (const std::exception& e)
    {
        lg2::error(
            "Failed to parse config file, ERROR = {ERROR}, FILE_PATH = {PATH}",
            "ERROR", e, "PATH", path);
        throw std::runtime_error("Failed to parse config file");
    }
}

/** @brief Returns action enum based on string
 *
 *  @param[in] action - action string
 *
 *  @return Action - action enum (On/Off/Blink)
 */
phosphor::led::Layout::Action getAction(const std::string& action)
{
    if (action == "On")
    {
        return phosphor::led::Layout::Action::On;
    }
    if (action == "Off")
    {
        return phosphor::led::Layout::Action::Off;
    }
    if (action == "Blink")
    {
        return phosphor::led::Layout::Action::Blink;
    }

    assert(false);
    return phosphor::led::Layout::Action::Blink;
}

static void loadJsonConfigV1GroupMember(const Json& member,
                                        phosphor::led::ActionSet& ledActions)
{
    auto name = member.value("Name", "");
    auto action = getAction(member.value("Action", ""));
    uint8_t dutyOn = member.value("DutyOn", 50);
    uint16_t period = member.value("Period", 0);

    const std::string priorityStr = member.value("Priority", "");
    std::optional<phosphor::led::Layout::Action> priority = std::nullopt;

    if (!priorityStr.empty())
    {
        priority = getAction(priorityStr);
    }

    phosphor::led::Layout::LedAction ledAction{name, action, dutyOn, period,
                                               priority};
    ledActions.emplace(ledAction);
}

/** @brief Resolve a single association endpoint string.
 *
 *  Raw endpoint string can be transformed in two ways:
 *    1. If the endpoint does not start with '/', prepend the inventory root
 *       "/xyz/openbmc_project/inventory/".
 *    2. Substitute the "${groupname}" token with the group name, optionally
 *       stripping a suffix from the group name first (endpointStrip).
 *
 *  @param[in] endpoint  - Raw "endpoint" value from the JSON.
 *  @param[in] groupName - Name of the LED group being parsed.
 *  @param[in] strip     - Suffix stripped from groupName before token
 *                         substitution (may be empty).
 *
 *  @return Fully-resolved absolute endpoint path.
 */
static sdbusplus::object_path resolveEndpoint(const std::string& endpoint,
                                              const std::string& groupName,
                                              const std::string& strip)
{
    static const sdbusplus::object_path inventoryRoot{
        "/xyz/openbmc_project/inventory"};
    static constexpr std::string_view groupnameToken = "${groupname}";

    std::string result = endpoint.starts_with('/')
                             ? endpoint
                             : inventoryRoot.str + '/' + endpoint;

    auto pos = result.find(groupnameToken);
    if (pos != std::string::npos)
    {
        std::string baseName = groupName;
        if (!strip.empty() && baseName.ends_with(strip))
        {
            baseName = baseName.substr(0, baseName.size() - strip.size());
        }
        result.replace(pos, groupnameToken.size(), baseName);
    }

    return sdbusplus::object_path{result};
}

/** @brief Parse one entry from a group's "associations" array and append to
 *         the associations vector.
 *
 *  @param[in]  assoc      - A single element of the "associations" JSON array.
 *  @param[in]  groupName  - Name of the LED group (passed to resolveEndpoint).
 *  @param[out] associations - Vector to append the resolved tuple to.
 */
static void loadJsonConfigV1GroupAssociation(
    const Json& assoc, const std::string& groupName,
    std::vector<phosphor::led::Layout::AssociationTuple>& associations)
{
    std::string fwd = assoc.value("forward", "identified_by");
    std::string rev = assoc.value("reverse", "identifying");
    std::string ep = assoc.value("endpoint", "");

    if (fwd.empty() || rev.empty() || ep.empty())
    {
        return;
    }

    associations.emplace_back(
        fwd, rev,
        resolveEndpoint(ep, groupName, assoc.value("endpointStrip", "")));
}

static void loadJsonConfigV1Group(const Json& entry,
                                  phosphor::led::GroupMap& ledMap)
{
    const Json empty{};

    fs::path tmpPath("/xyz/openbmc_project/led/groups");

    const std::string groupName = entry.value("group", "");

    tmpPath /= groupName;
    auto objpath = tmpPath.string();
    auto members = entry.value("members", empty);

    lg2::debug("config for '{GROUP}'", "GROUP", groupName);

    int priority = entry.value("Priority", 0);

    phosphor::led::ActionSet ledActions{};
    phosphor::led::Layout::GroupLayout groupLayout{};
    for (const auto& member : members)
    {
        loadJsonConfigV1GroupMember(member, ledActions);
    }

    // Generated an std::unordered_map of LedGroupNames to std::set of LEDs
    // containing the name and properties.
    groupLayout.actionSet = ledActions;
    groupLayout.priority = priority;

    for (const auto& assoc : entry.value("associations", Json::array()))
    {
        loadJsonConfigV1GroupAssociation(assoc, groupName,
                                         groupLayout.associations);
    }

    ledMap.emplace(objpath, groupLayout);
}

/** @brief Load JSON config and return led map (JSON version 1)
 *
 *  @return phosphor::led::GroupMap
 */
phosphor::led::GroupMap loadJsonConfigV1(const Json& json)
{
    phosphor::led::GroupMap ledMap{};

    // define the default JSON as empty
    const Json empty{};
    auto leds = json.value("leds", empty);

    for (const auto& entry : leds)
    {
        loadJsonConfigV1Group(entry, ledMap);
    }

    return ledMap;
}

/** @brief Load JSON config and return led map
 *
 *  @return phosphor::led::GroupMap
 */
phosphor::led::GroupMap loadJsonConfig(const fs::path& path)
{
    auto json = readJson(path);

    auto version = json.value("version", 1);
    switch (version)
    {
        case 1:
            return loadJsonConfigV1(json);

        default:
            lg2::error("Unsupported JSON Version: {VERSION}", "VERSION",
                       version);
            throw std::runtime_error("Unsupported version");
    }
}

/** @brief Get led map from LED groups JSON config
 *
 *  @param[in] config - Path to the JSON config.
 *  @return phosphor::led::GroupMap
 *
 *  @note if config is an empty string, daemon will interrogate dbus for
 *        compatible strings.
 */
phosphor::led::GroupMap getSystemLedMap(fs::path config)
{
    if (config.empty())
    {
        config = phosphor::led::getJsonConfig();
    }

    return loadJsonConfig(config);
}
