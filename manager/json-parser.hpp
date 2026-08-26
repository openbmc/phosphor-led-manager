#include "config.h"

#include "grouplayout.hpp"
#include "json-config.hpp"
#include "ledlayout.hpp"

#include <nlohmann/json.hpp>
#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/bus.hpp>
#include <sdbusplus/message/types.hpp>
#include <sdeventplus/event.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <map>
#include <optional>
#include <string_view>

namespace fs = std::filesystem;

using Json = nlohmann::json;

// Priority for a particular LED needs to stay SAME across all groups
using PriorityMap =
    std::unordered_map<std::string,
                       std::optional<phosphor::led::Layout::Action>>;

// Expanded template variable map: variable name -> list of substitution values
using TemplateVarsMap = std::map<std::string, std::vector<std::string>>;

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

/** @brief Parse one entry from a group's "associations" array and append to
 *         the associations vector.
 *
 *  @param[in]  assoc        - A single element of the "associations" JSON
 * array.
 *  @param[out] associations - Vector to append the resolved tuple to.
 */
static void loadJsonConfigV1GroupAssociation(
    const Json& assoc,
    std::vector<phosphor::led::Layout::AssociationTuple>& associations)
{
    // Valid forward/reverse pairs in xyz.openbmc_project.Led.Group
    // (forward is the link created on the LED group; reverse is the link on
    // the endpoint). This set must be kept in sync if that file is updated.
    static constexpr std::array<std::pair<std::string_view, std::string_view>,
                                2>
        validAssociations{{{"identified_by", "identifying"},
                           {"fault_identified_by", "fault_identifying"}}};

    std::string fwd = assoc.value("forward", "identified_by");
    std::string rev = assoc.value("reverse", "identifying");
    std::string ep = assoc.value("endpoint", "");

    if (fwd.empty() || rev.empty() || ep.empty())
    {
        return;
    }

    auto it = std::ranges::find_if(validAssociations, [&](const auto& p) {
        return p.first == fwd && p.second == rev;
    });
    if (it == validAssociations.end())
    {
        lg2::error("Invalid association '{FWD}'/'{REV}' -- not defined in "
                   "Led/Group.interface.yaml",
                   "FWD", fwd, "REV", rev);
        return;
    }

    associations.emplace_back(fwd, rev, sdbusplus::object_path(ep));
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
        loadJsonConfigV1GroupAssociation(assoc, groupLayout.associations);
    }

    ledMap.emplace(objpath, groupLayout);
}

/** @brief Expand one variable declaration into a vector of string values.
 *
 *  Two forms are accepted:
 *    - { "name": "x", "values": ["a","b","c"] }
 *    - { "name": "x", "base": "fan", "count": 3 }             -> fan0 fan1 fan2
 *    - { "name": "x", "base": "fan", "count": 3, "start": 1 } -> fan1 fan2 fan3
 *
 *  @param[in] varDecl - One element of the "vars" JSON array.
 *  @return Expanded string values, or std::nullopt if the declaration is
 *          invalid (error already logged).
 */
static std::optional<std::vector<std::string>> expandVar(const Json& varDecl)
{
    const bool hasValues = varDecl.contains("values");
    const bool hasBase = varDecl.contains("base");
    const bool hasCount = varDecl.contains("count");
    const std::string name = varDecl.value("name", "?");

    if (hasValues && (hasBase || hasCount))
    {
        lg2::error(
            "template_leds variable '{VAR}': cannot specify both 'values' and 'base'/'count'",
            "VAR", name);
        return std::nullopt;
    }
    if (!hasValues && !(hasBase && hasCount))
    {
        lg2::error(
            "template_leds variable '{VAR}': must specify either 'values' or both 'base' and 'count'",
            "VAR", name);
        return std::nullopt;
    }

    if (hasValues)
    {
        return varDecl.at("values").get<std::vector<std::string>>();
    }

    // Expand base + count form
    const std::string base = varDecl.value("base", "");
    const int count = varDecl.value("count", 0);
    const int start = varDecl.value("start", 0);

    if (count <= 0)
    {
        lg2::error(
            "template_leds variable '{VAR}': 'count' must be at least one",
            "VAR", name);
        return std::nullopt;
    }

    if (start < 0)
    {
        lg2::error(
            "template_leds variable '{VAR}': 'start' must be a non-negative integer",
            "VAR", name);
        return std::nullopt;
    }

    std::vector<std::string> result;
    result.reserve(static_cast<size_t>(count));
    for (int i = start; i < start + count; ++i)
    {
        result.push_back(base + std::to_string(i));
    }
    return result;
}

/** @brief Substitute ${varname} tokens in a template string.
 *
 *  Tokens whose name is not present in vars are left unchanged.
 *
 *  @param[in] tmpl  - String possibly containing ${varname} tokens.
 *  @param[in] vars  - Map of variable name -> expanded values array.
 *  @param[in] index - Index into each values array to use for substitution.
 *  @return String with all recognized tokens replaced.
 */
static std::string applyVars(const std::string& tmpl,
                             const TemplateVarsMap& vars, size_t index)
{
    std::string result = tmpl;
    for (const auto& [name, values] : vars)
    {
        const std::string token = "${" + name + "}";
        const std::string& value = values[index];
        std::string::size_type pos = 0;
        while ((pos = result.find(token, pos)) != std::string::npos)
        {
            result.replace(pos, token.size(), value);
            pos += value.size();
        }
    }
    return result;
}

/** @brief Build the name-to-values variable map from a template entry's
 *         "vars" array.
 *
 *  Expands each variable declaration and verifies that all arrays have the
 *  same length.  Returns std::nullopt (and logs an error) on any problem.
 *
 *  @param[in] varsJson  - The "vars" JSON array from a template_leds entry.
 *  @param[in] ctx       - Context string used in error messages.
 *  @return Map of variable name to expanded values, or std::nullopt on error.
 */
static std::optional<TemplateVarsMap> buildTemplateVarsMap(
    const Json& varsJson, const std::string& ctx)
{
    TemplateVarsMap vars;
    size_t nElements = 0;

    for (const auto& varDecl : varsJson)
    {
        const std::string varName = varDecl.value("name", "");
        if (varName.empty())
        {
            lg2::error("{CTX}: variable missing 'name' field, skipping entry",
                       "CTX", ctx);
            return std::nullopt;
        }
        auto expanded = expandVar(varDecl);
        if (!expanded)
        {
            lg2::error("{CTX}: invalid variable declaration, skipping entry",
                       "CTX", ctx);
            return std::nullopt;
        }
        if (vars.empty())
        {
            nElements = expanded->size();
        }
        else if (expanded->size() != nElements)
        {
            lg2::error(
                "{CTX}: variables have different lengths, skipping entry",
                "CTX", ctx);
            return std::nullopt;
        }
        vars.emplace(varName, std::move(*expanded));
    }

    return vars;
}

/** @brief Expand all group templates for one variable index and load them.
 *
 *  @param[in]  groups    - The "groups" JSON array from a template_leds entry.
 *  @param[in]  vars      - Expanded variable map (name -> values).
 *  @param[out] ledMap    - Destination group map.
 */
static void loadTemplateConfigs(const Json& groups, const TemplateVarsMap& vars,
                                phosphor::led::GroupMap& ledMap)
{
    const size_t nElements = vars.empty() ? 0 : vars.begin()->second.size();

    for (size_t i = 0; i < nElements; ++i)
    {
        for (const auto& groupTmpl : groups)
        {
            Json concrete = groupTmpl;

            concrete["group"] =
                applyVars(groupTmpl.value("group", ""), vars, i);

            if (groupTmpl.contains("members"))
            {
                for (auto& m : concrete["members"])
                {
                    if (m.contains("Name"))
                    {
                        m["Name"] = applyVars(m.value("Name", ""), vars, i);
                    }
                }
            }

            if (groupTmpl.contains("associations"))
            {
                for (auto& a : concrete["associations"])
                {
                    if (a.contains("endpoint"))
                    {
                        a["endpoint"] =
                            applyVars(a.value("endpoint", ""), vars, i);
                    }
                }
            }

            loadJsonConfigV1Group(concrete, ledMap);
        }
    }
}

/** @brief Expand one template_leds entry and insert resulting groups into
 * ledMap.
 *
 *  Reads "vars" and "groups" from entry, expands each variable, then iterates
 *  all variable arrays in lockstep by index.  For each index substitutes
 *  ${varname} tokens in:
 *    - the "group" name
 *    - each element's "Name" field within *  "members", and
 *    - each element's "endpoint" field within "associations".
 *  Then calls loadJsonConfigV1Group() for each resulting group.
 *
 *  If the entry is structurally invalid the entry is skipped and an error is
 *  logged; no exception is thrown.
 *
 *  @param[in]  entry      - One element of the "template_leds" JSON array.
 *  @param[out] ledMap     - Destination group map.
 *  @param[in]  entryIndex - Zero-based index of this entry (for log context).
 */
static void loadJsonConfigV1TemplateEntry(
    const Json& entry, phosphor::led::GroupMap& ledMap, size_t entryIndex)
{
    const std::string ctx = std::format("template_leds[{}]", entryIndex);

    if (!entry.contains("vars") || entry.at("vars").empty())
    {
        lg2::error("{CTX}: 'vars' must be a non-empty array, skipping entry",
                   "CTX", ctx);
        return;
    }

    if (!entry.contains("groups") || entry.at("groups").empty())
    {
        lg2::error("{CTX}: 'groups' must be a non-empty array, skipping entry",
                   "CTX", ctx);
        return;
    }

    for (const auto& grp : entry.at("groups"))
    {
        if (grp.value("group", "").empty())
        {
            lg2::error(
                "{CTX}: each group template must have a non-empty 'group' field, skipping entry",
                "CTX", ctx);
            return;
        }
    }

    auto vars = buildTemplateVarsMap(entry.at("vars"), ctx);
    if (!vars)
    {
        return;
    }

    loadTemplateConfigs(entry.at("groups"), *vars, ledMap);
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

    size_t entryIndex = 0;
    for (const auto& entry : json.value("template_leds", Json::array()))
    {
        loadJsonConfigV1TemplateEntry(entry, ledMap, entryIndex);
        ++entryIndex;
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
