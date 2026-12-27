#pragma once

#include "grouplayout.hpp"
#include "ledlayout.hpp"

#include <nlohmann/json.hpp>
#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/bus.hpp>
#include <sdeventplus/event.hpp>

#include <filesystem>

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
auto readJson(const fs::path& path) -> Json;

/** @brief Returns action enum based on string
 *
 *  @param[in] action - action string
 *
 *  @return Action - action enum (On/Off/Blink)
 */
auto getAction(const std::string& action) -> phosphor::led::Layout::Action;

/** @brief Load JSON config and return led map (JSON version 1)
 *
 *  @return phosphor::led::GroupMap
 */
auto loadJsonConfigV1(const Json& json) -> phosphor::led::GroupMap;

/** @brief Load JSON config and return led map
 *
 *  @return phosphor::led::GroupMap
 */
auto loadJsonConfig(const fs::path& path) -> phosphor::led::GroupMap;

/** @brief Get led map from LED groups JSON config
 *
 *  @param[in] config - Path to the JSON config.
 *  @return phosphor::led::GroupMap
 *
 *  @note if config is an empty string, daemon will interrogate dbus for
 *        compatible strings.
 */
auto getSystemLedMap(fs::path config) -> phosphor::led::GroupMap;
