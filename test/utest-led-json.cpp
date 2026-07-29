#include "json-parser.hpp"

#include <gtest/gtest.h>

TEST(loadJsonConfig, testGoodPath)
{
    static constexpr auto jsonPath = "config/led-group-config.json";
    auto ledMap = loadJsonConfig(jsonPath);

    std::string objPath = "/xyz/openbmc_project/led/groups";
    std::string bmcBooted = objPath + "/bmc_booted";
    std::string powerOn = objPath + "/power_on";
    std::string powerOff = objPath + "/power_off";
    std::string enclosureIdentify = objPath + "/enclosure_identify";

    ASSERT_EQ(ledMap.contains(bmcBooted), true);
    ASSERT_EQ(ledMap.contains(powerOn), true);
    ASSERT_EQ(ledMap.contains(powerOff), true);
    ASSERT_EQ(ledMap.contains(enclosureIdentify), true);

    auto& bmcBootedActions = ledMap.at(bmcBooted).actionSet;
    auto& powerOnActions = ledMap.at(powerOn).actionSet;
    auto& powerOffActions = ledMap.at(powerOff).actionSet;
    auto& enclosureIdentifyActions = ledMap.at(enclosureIdentify).actionSet;

    for (const auto& group : bmcBootedActions)
    {
        ASSERT_EQ(group.name, "heartbeat");
        ASSERT_EQ(group.action, phosphor::led::Layout::Action::On);
        ASSERT_EQ(group.dutyOn, 50);
        ASSERT_EQ(group.period, 0);
        ASSERT_EQ(group.priority, phosphor::led::Layout::Action::Blink);
    }

    for (const auto& group : powerOnActions)
    {
        ASSERT_EQ(group.name, "power");
        ASSERT_EQ(group.action, phosphor::led::Layout::Action::On);
        ASSERT_EQ(group.dutyOn, 50);
        ASSERT_EQ(group.period, 0);
        ASSERT_EQ(group.priority, phosphor::led::Layout::Action::On);
    }
    for (const auto& group : powerOffActions)
    {
        ASSERT_EQ(group.name, "power_off_led");
        ASSERT_EQ(group.action, phosphor::led::Layout::Action::Off);
        ASSERT_EQ(group.priority, phosphor::led::Layout::Action::Off);
    }

    for (const auto& group : enclosureIdentifyActions)
    {
        if (group.name == "front_id")
        {
            ASSERT_EQ(group.action, phosphor::led::Layout::Action::Blink);
            ASSERT_EQ(group.dutyOn, 50);
            ASSERT_EQ(group.period, 1000);
            ASSERT_EQ(group.priority, phosphor::led::Layout::Action::Blink);
        }
        else if (group.name == "rear_id")
        {
            ASSERT_EQ(group.action, phosphor::led::Layout::Action::Blink);
            ASSERT_EQ(group.dutyOn, 50);
            ASSERT_EQ(group.period, 1000);
            ASSERT_EQ(group.priority, phosphor::led::Layout::Action::Blink);
        }
        else
        {
            ASSERT_TRUE(false);
        }
    }

    auto& enclosureIdentifyAssocs = ledMap.at(enclosureIdentify).associations;
    ASSERT_EQ(enclosureIdentifyAssocs.size(), 1U);
    ASSERT_EQ(std::get<0>(enclosureIdentifyAssocs[0]), "identified_by");
    ASSERT_EQ(std::get<1>(enclosureIdentifyAssocs[0]), "identifying");
    ASSERT_EQ(std::get<2>(enclosureIdentifyAssocs[0]),
              "/xyz/openbmc_project/inventory/system/board/Test_System");

    // groups without associations have an empty vector
    ASSERT_EQ(ledMap.at(bmcBooted).associations.size(), 0U);
    ASSERT_EQ(ledMap.at(powerOn).associations.size(), 0U);
    ASSERT_EQ(ledMap.at(powerOff).associations.size(), 0U);
}
