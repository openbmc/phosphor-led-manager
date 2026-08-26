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
    auto tmp = fs::temp_directory_path() / "utest-template-leds.json";
    {
        std::ofstream f(tmp);
        f << json;
    }
    auto map = loadJsonConfig(tmp);
    fs::remove(tmp);
    return map;
}

TEST(TemplateLeds, singleVarBaseCount)
{
    auto ledMap = parseInline(R"({
        "template_leds": [
            {
                "vars": [ { "name": "fan", "base": "fan", "count": 3 } ],
                "groups": [
                    {
                        "group": "${fan}_identify",
                        "members": [
                            {"Name": "${fan}_led", "Action": "Blink",
                             "Priority": "Blink", "DutyOn": 50, "Period": 1000}
                        ]
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path base{"/xyz/openbmc_project/led/groups"};
    EXPECT_TRUE(ledMap.contains(base / "fan0_identify"));
    EXPECT_TRUE(ledMap.contains(base / "fan1_identify"));
    EXPECT_TRUE(ledMap.contains(base / "fan2_identify"));
    EXPECT_EQ(ledMap.size(), 3U);

    // Spot-check member Name substitution
    const auto& actions = ledMap.at(base / "fan1_identify").actionSet;
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions.begin()->name, "fan1_led");
}

TEST(TemplateLeds, singleVarValues)
{
    auto ledMap = parseInline(R"({
        "template_leds": [
            {
                "vars": [
                    { "name": "mod", "values": ["module_a", "module_b"] }
                ],
                "groups": [
                    {
                        "group": "${mod}_fault",
                        "members": [
                            {"Name": "${mod}_led", "Action": "On",
                             "Priority": "Blink"}
                        ]
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path base{"/xyz/openbmc_project/led/groups"};
    EXPECT_TRUE(ledMap.contains(base / "module_a_fault"));
    EXPECT_TRUE(ledMap.contains(base / "module_b_fault"));
    EXPECT_EQ(ledMap.size(), 2U);

    const auto& actions = ledMap.at(base / "module_b_fault").actionSet;
    ASSERT_EQ(actions.size(), 1U);
    EXPECT_EQ(actions.begin()->name, "module_b_led");
}

TEST(TemplateLeds, twoVars)
{
    auto ledMap = parseInline(R"({
        "template_leds": [
            {
                "vars": [
                    { "name": "cpu",     "base": "cpu",         "count": 2 },
                    { "name": "cpu_led", "base": "psled", "count": 2 }
                ],
                "groups": [
                    {
                        "group": "${cpu}_identify",
                        "members": [
                            {"Name": "${cpu_led}", "Action": "Blink",
                             "Priority": "Blink", "DutyOn": 50, "Period": 1000}
                        ]
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path base{"/xyz/openbmc_project/led/groups"};
    ASSERT_TRUE(ledMap.contains(base / "cpu0_identify"));
    ASSERT_TRUE(ledMap.contains(base / "cpu1_identify"));

    EXPECT_EQ(ledMap.at(base / "cpu0_identify").actionSet.begin()->name,
              "psled0");
    EXPECT_EQ(ledMap.at(base / "cpu1_identify").actionSet.begin()->name,
              "psled1");
}

TEST(TemplateLeds, varSubstitutedInAssociationEndpoint)
{
    auto ledMap = parseInline(R"({
        "template_leds": [
            {
                "vars": [ { "name": "fan", "base": "fan", "count": 2 } ],
                "groups": [
                    {
                        "group": "${fan}_identify",
                        "members": [
                            {"Name": "${fan}_led", "Action": "Blink",
                             "Priority": "Blink"}
                        ],
                        "associations": [
                            { "endpoint": "/xyz/openbmc_project/inventory/system/chassis/motherboard/${fan}" }
                        ]
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path base{"/xyz/openbmc_project/led/groups"};
    ASSERT_TRUE(ledMap.contains(base / "fan0_identify"));
    ASSERT_TRUE(ledMap.contains(base / "fan1_identify"));

    const auto& assocs0 = ledMap.at(base / "fan0_identify").associations;
    ASSERT_EQ(assocs0.size(), 1U);
    EXPECT_EQ(std::get<2>(assocs0[0]),
              "/xyz/openbmc_project/inventory/system/chassis/motherboard/fan0");

    const auto& assocs1 = ledMap.at(base / "fan1_identify").associations;
    ASSERT_EQ(assocs1.size(), 1U);
    EXPECT_EQ(std::get<2>(assocs1[0]),
              "/xyz/openbmc_project/inventory/system/chassis/motherboard/fan1");
}

TEST(TemplateLeds, templateLedsAndLedsCoexist)
{
    auto ledMap = parseInline(R"({
        "leds": [
            {
                "group": "enclosure_identify",
                "members": [
                    {"Name": "enc_led", "Action": "Blink", "Priority": "Blink"}
                ]
            }
        ],
        "template_leds": [
            {
                "vars": [ { "name": "fan", "base": "fan", "count": 2 } ],
                "groups": [
                    {
                        "group": "${fan}_identify",
                        "members": [
                            {"Name": "${fan}_led", "Action": "Blink",
                             "Priority": "Blink"}
                        ]
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path base{"/xyz/openbmc_project/led/groups"};
    EXPECT_TRUE(ledMap.contains(base / "enclosure_identify"));
    EXPECT_TRUE(ledMap.contains(base / "fan0_identify"));
    EXPECT_TRUE(ledMap.contains(base / "fan1_identify"));
    EXPECT_EQ(ledMap.size(), 3U);
}

TEST(TemplateLeds, startSpecified)
{
    auto ledMap = parseInline(R"({
        "template_leds": [
            {
                "vars": [
                    { "name": "fan", "base": "fan", "count": 3, "start": 1 }
                ],
                "groups": [
                    {
                        "group": "${fan}_identify",
                        "members": [
                            {"Name": "${fan}_led", "Action": "Blink",
                             "Priority": "Blink"}
                        ]
                    }
                ]
            }
        ]
    })");

    const sdbusplus::object_path base{"/xyz/openbmc_project/led/groups"};
    EXPECT_FALSE(ledMap.contains(base / "fan0_identify"));
    EXPECT_TRUE(ledMap.contains(base / "fan1_identify"));
    EXPECT_TRUE(ledMap.contains(base / "fan2_identify"));
    EXPECT_TRUE(ledMap.contains(base / "fan3_identify"));
    EXPECT_EQ(ledMap.size(), 3U);
}

static void assertTemplateSkipped(const std::string& json)
{
    auto map = parseInline(json);
    ASSERT_TRUE(map.empty());
}

TEST(TemplateLeds, missingVars)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "groups": [
                    { "group": "fan0_identify", "members": [] }
                ]
            }
        ]
    })");
}

TEST(TemplateLeds, emptyVars)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "vars": [],
                "groups": [
                    { "group": "fan0_identify", "members": [] }
                ]
            }
        ]
    })");
}

TEST(TemplateLeds, missingGroups)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "vars": [ { "name": "fan", "base": "fan", "count": 2 } ]
            }
        ]
    })");
}

TEST(TemplateLeds, emptyGroups)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "vars": [ { "name": "fan", "base": "fan", "count": 2 } ],
                "groups": []
            }
        ]
    })");
}

TEST(TemplateLeds, varWithNeitherForm)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "vars": [ { "name": "fan" } ],
                "groups": [
                    { "group": "${fan}_identify", "members": [] }
                ]
            }
        ]
    })");
}

TEST(TemplateLeds, varWithBothForms)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "vars": [
                    { "name": "fan", "values": ["fan0","fan1"],
                      "base": "fan", "count": 2 }
                ],
                "groups": [
                    { "group": "${fan}_identify", "members": [] }
                ]
            }
        ]
    })");
}

TEST(TemplateLeds, nonPositiveCount)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "vars": [ { "name": "fan", "base": "fan", "count": 0 } ],
                "groups": [
                    { "group": "${fan}_identify", "members": [] }
                ]
            }
        ]
    })");
}

TEST(TemplateLeds, negativeStart)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "vars": [ { "name": "fan", "base": "fan", "count": 2, "start": -1 } ],
                "groups": [
                    { "group": "${fan}_identify", "members": [] }
                ]
            }
        ]
    })");
}

TEST(TemplateLeds, emptyGroupField)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "vars": [ { "name": "fan", "base": "fan", "count": 2 } ],
                "groups": [
                    { "group": "", "members": [] }
                ]
            }
        ]
    })");
}

TEST(TemplateLeds, emptyVarName)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "vars": [ { "name": "", "base": "fan", "count": 2 } ],
                "groups": [
                    { "group": "${}_identify", "members": [] }
                ]
            }
        ]
    })");
}

TEST(TemplateLeds, missingVarName)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "vars": [ { "base": "fan", "count": 2 } ],
                "groups": [
                    { "group": "fan_identify", "members": [] }
                ]
            }
        ]
    })");
}

TEST(TemplateLeds, mismatchedVarLengths)
{
    assertTemplateSkipped(R"({
        "template_leds": [
            {
                "vars": [
                    { "name": "cpu",     "base": "cpu",     "count": 2 },
                    { "name": "cpu_led", "base": "pca_cpu", "count": 3 }
                ],
                "groups": [
                    { "group": "${cpu}_identify", "members": [] }
                ]
            }
        ]
    })");
}

TEST(TemplateLeds, badEntrySkippedValidEntryLoaded)
{
    auto map = parseInline(R"({
        "template_leds": [
            {
                "vars": [],
                "groups": [ { "group": "fanbad_identify", "members": [] } ]
            },
            {
                "vars": [ { "name": "n", "values": ["fan0", "fan1"] } ],
                "groups": [ { "group": "${n}_identify", "members": [] } ]
            }
        ]
    })");
    const sdbusplus::object_path base{"/xyz/openbmc_project/led/groups"};
    ASSERT_EQ(map.size(), 2U);
    EXPECT_TRUE(map.contains(base / "fan0_identify"));
    EXPECT_TRUE(map.contains(base / "fan1_identify"));
    EXPECT_FALSE(map.contains(base / "fanbad_identify"));
}
