#include "json-config.hpp"

#include "utils.hpp"

#include <phosphor-logging/lg2.hpp>
#include <sdbusplus/exception.hpp>
#include <sdeventplus/event.hpp>
#include <xyz/openbmc_project/Inventory/Decorator/Compatible/common.hpp>

#include <filesystem>

using InventoryDecoratorCompatible =
    sdbusplus::common::xyz::openbmc_project::inventory::decorator::Compatible;

namespace phosphor
{
namespace led
{

JsonConfig::JsonConfig(sdbusplus::bus_t& bus, sdeventplus::Event& event) :
    event(event)
{
    match = std::make_unique<sdbusplus::match>(
        bus,
        sdbusplus::match_rules::interfacesAdded() +
            sdbusplus::match_rules::sender("xyz.openbmc_project.EntityManager"),
        [this](sdbusplus::message_t& m) { ifacesAddedCallback(m); });
    getFilePath();

    if (!confFile.empty())
    {
        match.reset();
    }
}

auto JsonConfig::filePathExists(const std::vector<std::string>& names) -> bool
{
    auto it =
        std::find_if(names.begin(), names.end(), [this](const auto& name) {
            auto configFileName = name + ".json";
            auto configFilePath = fs::path{confBasePath} / configFileName;
            if (fs::exists(configFilePath))
            {
                confFile = configFilePath;
                return true;
            }
            return false;
        });
    return it != names.end();
}

void JsonConfig::ifacesAddedCallback(sdbusplus::message_t& msg)
{
    sdbusplus::object_path path;
    std::unordered_map<
        std::string,
        std::unordered_map<std::string, std::variant<std::vector<std::string>>>>
        interfaces;

    msg.read(path, interfaces);

    if (!interfaces.contains(InventoryDecoratorCompatible::interface))
    {
        return;
    }

    // Get the "Name" property value of the
    // "xyz.openbmc_project.Inventory.Decorator.Compatible" interface
    const auto& properties =
        interfaces.at(InventoryDecoratorCompatible::interface);

    if (!properties.contains(
            InventoryDecoratorCompatible::property_names::names))
    {
        return;
    }
    auto names = std::get<std::vector<std::string>>(
        properties.at(InventoryDecoratorCompatible::property_names::names));

    if (filePathExists(names))
    {
        match.reset();

        // This results in event.loop() exiting in getSystemLedMap
        event.exit(0);
    }
}

void JsonConfig::getFilePath()
{
    // Check override location
    confFile = fs::path{confOverridePath} / confFileName;
    if (fs::exists(confFile))
    {
        return;
    }

    // If the default file is there, use it
    confFile = fs::path{confBasePath} / confFileName;
    if (fs::exists(confFile))
    {
        return;
    }
    confFile.clear();

    try
    {
        // Get all objects implementing the compatible interface
        auto objects = phosphor::led::utils::DBusHandler::getSubTreePaths(
            "/", InventoryDecoratorCompatible::interface);
        for (const auto& path : objects)
        {
            try
            {
                // Retrieve json config compatible relative path locations
                auto value = phosphor::led::utils::DBusHandler::getProperty(
                    path, InventoryDecoratorCompatible::interface,
                    InventoryDecoratorCompatible::property_names::names);

                auto confCompatValues =
                    std::get<std::vector<std::string>>(value);

                // Look for a config file at each name relative to the base
                // path and use the first one found
                if (filePathExists(confCompatValues))
                {
                    // Use the first config file found at a listed location
                    break;
                }
                confFile.clear();
            }
            catch (const sdbusplus::exception_t& e)
            {
                // Property unavailable on object.
                lg2::error(
                    "Failed to get Names property, ERROR = {ERROR}, INTERFACE = {INTERFACE}, PATH = {PATH}",
                    "ERROR", e, "INTERFACE",
                    InventoryDecoratorCompatible::interface, "PATH", path);

                confFile.clear();
            }
        }
    }
    catch (const sdbusplus::exception_t& e)
    {
        lg2::error(
            "Failed to call the SubTreePaths method, ERROR = {ERROR}, INTERFACE = {INTERFACE}",
            "ERROR", e, "INTERFACE", InventoryDecoratorCompatible::interface);
    }
    return;
}

/** Blocking call to find the JSON Config from DBus. */
auto getJsonConfig() -> fs::path
{
    // Get a new Dbus
    auto bus = sdbusplus::bus::new_bus();

    // Get a new event loop
    auto event = sdeventplus::Event::get_new();

    // Attach the bus to sd_event to service user requests
    bus.attach_event(event.get(), SD_EVENT_PRIORITY_IMPORTANT);
    phosphor::led::JsonConfig jsonConfig(bus, event);

    // The event loop will be terminated from inside of a function in JsonConfig
    // after finding the configuration file
    if (jsonConfig.getConfFile().empty())
    {
        event.loop();
    }

    // Detach the bus from its sd_event event loop object
    bus.detach_event();

    return jsonConfig.getConfFile();
}

} // namespace led
} // namespace phosphor
