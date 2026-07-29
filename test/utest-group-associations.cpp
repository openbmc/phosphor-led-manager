// SPDX-License-Identifier: Apache-2.0

#include "json-parser.hpp"

#include <sdbusplus/message/types.hpp>

#include <filesystem>
#include <fstream>

#include <gtest/gtest.h>

/** Build a GroupMap from an inline JSON string via a temporary file. */
static phosphor::led::GroupMap parseInline(const std::string& json)
{
    namespace fs = std::filesystem;
    auto tmp = fs::temp_directory_path() / "utest-group-assoc.json";
    {
        std::ofstream f(tmp);
        f << json;
    }
    auto map = loadJsonConfig(tmp);
    fs::remove(tmp);
    return map;
}

using AssocTuple = phosphor::led::Layout::AssociationTuple;

/** Return true if assocs contains a tuple with the given endpoint. */
static bool hasEndpoint(const std::vector<AssocTuple>& assocs,
                        const std::string& endpoint)
{
    return std::any_of(assocs.begin(), assocs.end(),
                       [&endpoint](const AssocTuple& t) {
                           return std::get<2>(t) == endpoint;
                       });
}

TEST(GroupAssociations, parseSingleAssociation)
{
    auto ledMap = parseInline(R"({
        "leds": [
            {
                "group": "enclosure_identify",
                "members": [
                    {"Name": "id_led", "Action": "Blink", "Priority": "Blink",
                     "DutyOn": 50, "Period": 1000}
                ],
                "associations": [
                    {
                        "forward": "custom_fwd",
                        "reverse": "custom_rev",
                        "endpoint": "/xyz/openbmc_project/inventory/system/board/My_System"
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path path{
        "/xyz/openbmc_project/led/groups/enclosure_identify"};
    ASSERT_TRUE(ledMap.contains(path));

    const auto& layout = ledMap.at(path);
    ASSERT_EQ(layout.actionSet.size(), 1U);
    const auto& action = *layout.actionSet.begin();
    EXPECT_EQ(action.name, "id_led");
    EXPECT_EQ(action.action, phosphor::led::Layout::Action::Blink);
    EXPECT_EQ(action.dutyOn, 50);
    EXPECT_EQ(action.period, 1000);

    const auto& assocs = ledMap.at(path).associations;
    ASSERT_EQ(assocs.size(), 1U);
    EXPECT_EQ(std::get<0>(assocs[0]), "custom_fwd");
    EXPECT_EQ(std::get<1>(assocs[0]), "custom_rev");
    EXPECT_EQ(std::get<2>(assocs[0]),
              "/xyz/openbmc_project/inventory/system/board/My_System");
}

TEST(GroupAssociations, parseMultipleAssociations)
{
    auto ledMap = parseInline(R"({
        "leds": [
            {
                "group": "enclosure_identify",
                "members": [
                    {"Name": "id_led", "Action": "Blink", "Priority": "Blink"}
                ],
                "associations": [
                    {
                        "forward": "identified_by",
                        "reverse": "identifying",
                        "endpoint": "/xyz/openbmc_project/inventory/system/board/System_A"
                    },
                    {
                        "forward": "identified_by",
                        "reverse": "identifying",
                        "endpoint": "/xyz/openbmc_project/inventory/system/board/System_B"
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path path{
        "/xyz/openbmc_project/led/groups/enclosure_identify"};
    ASSERT_TRUE(ledMap.contains(path));

    const auto& assocs = ledMap.at(path).associations;
    ASSERT_EQ(assocs.size(), 2U);
    EXPECT_TRUE(hasEndpoint(
        assocs, "/xyz/openbmc_project/inventory/system/board/System_A"));
    EXPECT_TRUE(hasEndpoint(
        assocs, "/xyz/openbmc_project/inventory/system/board/System_B"));
}

TEST(GroupAssociations, noAssociationsKey)
{
    auto ledMap = parseInline(R"({
        "leds": [
            {
                "group": "bmc_booted",
                "members": [
                    {"Name": "heartbeat", "Action": "On", "Priority": "Blink"}
                ]
            }
        ]
    })");

    const sdbusplus::object_path path{
        "/xyz/openbmc_project/led/groups/bmc_booted"};
    ASSERT_TRUE(ledMap.contains(path));
    EXPECT_TRUE(ledMap.at(path).associations.empty());
}

TEST(GroupAssociations, emptyAssociationsArray)
{
    auto ledMap = parseInline(R"({
        "leds": [
            {
                "group": "bmc_booted",
                "members": [
                    {"Name": "heartbeat", "Action": "On", "Priority": "Blink"}
                ],
                "associations": []
            }
        ]
    })");

    const sdbusplus::object_path path{
        "/xyz/openbmc_project/led/groups/bmc_booted"};
    ASSERT_TRUE(ledMap.contains(path));
    EXPECT_TRUE(ledMap.at(path).associations.empty());
}

TEST(GroupAssociations, incompleteAssociationEntrySkipped)
{
    auto ledMap = parseInline(R"({
        "leds": [
            {
                "group": "enclosure_identify",
                "members": [
                    {"Name": "id_led", "Action": "Blink", "Priority": "Blink"}
                ],
                "associations": [
                    {
                        "forward": "identified_by",
                        "reverse": "identifying"
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path path{
        "/xyz/openbmc_project/led/groups/enclosure_identify"};
    ASSERT_TRUE(ledMap.contains(path));
    EXPECT_TRUE(ledMap.at(path).associations.empty());
}

TEST(GroupAssociations, mixedValidAndIncompleteEntries)
{
    auto ledMap = parseInline(R"({
        "leds": [
            {
                "group": "enclosure_identify",
                "members": [
                    {"Name": "id_led", "Action": "Blink", "Priority": "Blink"}
                ],
                "associations": [
                    {
                        "forward": "identified_by",
                        "reverse": "identifying",
                        "endpoint": "/xyz/openbmc_project/inventory/system/board/My_System"
                    },
                    {
                        "forward": "identified_by"
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path path{
        "/xyz/openbmc_project/led/groups/enclosure_identify"};
    ASSERT_TRUE(ledMap.contains(path));

    const auto& assocs = ledMap.at(path).associations;
    ASSERT_EQ(assocs.size(), 1U);
    EXPECT_TRUE(hasEndpoint(
        assocs, "/xyz/openbmc_project/inventory/system/board/My_System"));
}

TEST(ResolveEndpoint, absolutePath)
{
    EXPECT_EQ(resolveEndpoint("/xyz/openbmc_project/inventory/system/chassis"),
              "/xyz/openbmc_project/inventory/system/chassis");
}

TEST(ResolveEndpoint, relativePath)
{
    EXPECT_EQ(resolveEndpoint("system/chassis"),
              "/xyz/openbmc_project/inventory/system/chassis");
}

TEST(GroupAssociations, forwardReverseOmitted)
{
    auto ledMap = parseInline(R"({
        "leds": [
            {
                "group": "enclosure_identify",
                "members": [
                    {"Name": "id_led", "Action": "Blink", "Priority": "Blink"}
                ],
                "associations": [
                    {
                        "endpoint": "/xyz/openbmc_project/inventory/system/chassis"
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path path{
        "/xyz/openbmc_project/led/groups/enclosure_identify"};
    ASSERT_TRUE(ledMap.contains(path));

    const auto& assocs = ledMap.at(path).associations;
    ASSERT_EQ(assocs.size(), 1U);
    EXPECT_EQ(std::get<0>(assocs[0]), "identified_by");
    EXPECT_EQ(std::get<1>(assocs[0]), "identifying");
    EXPECT_EQ(std::get<2>(assocs[0]),
              "/xyz/openbmc_project/inventory/system/chassis");
}

TEST(GroupAssociations, relativeEndpoint)
{
    auto ledMap = parseInline(R"({
        "leds": [
            {
                "group": "enclosure_identify",
                "members": [
                    {"Name": "id_led", "Action": "Blink", "Priority": "Blink"}
                ],
                "associations": [
                    {
                        "endpoint": "system/chassis"
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path path{
        "/xyz/openbmc_project/led/groups/enclosure_identify"};
    ASSERT_TRUE(ledMap.contains(path));

    const auto& assocs = ledMap.at(path).associations;
    ASSERT_EQ(assocs.size(), 1U);
    EXPECT_EQ(std::get<2>(assocs[0]),
              "/xyz/openbmc_project/inventory/system/chassis");
}

TEST(GroupAssociations, relativeEndpointAppliedToMultipleAssociations)
{
    auto ledMap = parseInline(R"({
        "leds": [
            {
                "group": "enclosure_identify",
                "members": [
                    {"Name": "id_led", "Action": "Blink", "Priority": "Blink"}
                ],
                "associations": [
                    { "endpoint": "system/chassis" },
                    { "endpoint": "system/board/My_Board" }
                ]
            }
        ]
    })");

    const sdbusplus::object_path path{
        "/xyz/openbmc_project/led/groups/enclosure_identify"};
    ASSERT_TRUE(ledMap.contains(path));

    const auto& assocs = ledMap.at(path).associations;
    ASSERT_EQ(assocs.size(), 2U);
    EXPECT_TRUE(
        hasEndpoint(assocs, "/xyz/openbmc_project/inventory/system/chassis"));
    EXPECT_TRUE(hasEndpoint(
        assocs, "/xyz/openbmc_project/inventory/system/board/My_Board"));
}
