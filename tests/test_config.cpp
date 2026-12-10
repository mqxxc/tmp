#include "test_framework.h"

#include <string>

#include "gzapp/config.h"
#include "gzapp/register.h"
#include "gzapp/sensor.h"

TEST_CASE(config_basic_sections) {
    const std::string text =
        "# leading comment\n"
        "global = 1\n"
        "\n"
        "[sensor]\n"
        "address = 0x36\n"
        "name = \"i2c bus #1\"\n"
        "\n"
        "[sensor.init]\n"
        "w = 0x0100 0x01\n"
        "w = 0x0101 0x02\n";

    gzapp::Config config;
    std::string err;
    CHECK(gzapp::Config::parseString(text, config, err));
    CHECK(err.empty());
    CHECK_STR_EQ(config.get("", "global"), "1");
    CHECK_STR_EQ(config.get("sensor", "address"), "0x36");
    CHECK_STR_EQ(config.get("sensor", "name"), "i2c bus #1");
    CHECK(config.hasSection("sensor.init"));

    const auto init = config.entries("sensor.init");
    CHECK_EQ(init.size(), 2);
    CHECK_STR_EQ(init[0].key, "w");
    CHECK_STR_EQ(init[0].value, "0x0100 0x01");
    CHECK_STR_EQ(init[1].value, "0x0101 0x02");
}

TEST_CASE(config_duplicate_keys_last_wins) {
    const std::string text =
        "[app]\n"
        "port = 1\n"
        "port = 2\n";
    gzapp::Config config;
    std::string err;
    CHECK(gzapp::Config::parseString(text, config, err));
    CHECK_STR_EQ(config.get("app", "port"), "2");
    CHECK_EQ(config.entries("app").size(), 2);
}

TEST_CASE(config_inline_comments) {
    const std::string text =
        "[app]\n"
        "a = 5 # comment\n"
        "b = 6 ; another\n"
        "c = \"x # y\" # tail\n";
    gzapp::Config config;
    std::string err;
    CHECK(gzapp::Config::parseString(text, config, err));
    CHECK_STR_EQ(config.get("app", "a"), "5");
    CHECK_STR_EQ(config.get("app", "b"), "6");
    CHECK_STR_EQ(config.get("app", "c"), "x # y");
}

TEST_CASE(config_section_order) {
    const std::string text =
        "[b]\n"
        "x = 1\n"
        "[a]\n"
        "x = 2\n"
        "[b]\n"
        "y = 3\n";
    gzapp::Config config;
    std::string err;
    CHECK(gzapp::Config::parseString(text, config, err));
    const auto sections = config.sections();
    CHECK_EQ(sections.size(), 2);
    CHECK_STR_EQ(sections[0], "b");
    CHECK_STR_EQ(sections[1], "a");
}

TEST_CASE(config_errors) {
    gzapp::Config config;
    std::string err;
    CHECK(!gzapp::Config::parseString("[sensor\nx = 1\n", config, err));
    CHECK(!err.empty());

    CHECK(!gzapp::Config::parseString("no equals sign\n", config, err));
    CHECK(!gzapp::Config::parseString("[]\n", config, err));
}

TEST_CASE(config_parse_integer) {
    long long value = 0;
    CHECK(gzapp::parseInteger("0x36", value));
    CHECK_EQ(value, 0x36);
    CHECK(gzapp::parseInteger("123", value));
    CHECK_EQ(value, 123);
    CHECK(gzapp::parseInteger("-5", value));
    CHECK_EQ(value, -5);
    CHECK(gzapp::parseInteger(" 0XFF ", value));
    CHECK_EQ(value, 255);

    CHECK(!gzapp::parseInteger("", value));
    CHECK(!gzapp::parseInteger("12abc", value));
    CHECK(!gzapp::parseInteger("0x", value));
    CHECK(!gzapp::parseInteger("1 2", value));
}

TEST_CASE(config_parse_boolean) {
    bool value = false;
    CHECK(gzapp::parseBoolean("true", value));
    CHECK(value);
    CHECK(gzapp::parseBoolean("YES", value));
    CHECK(value);
    CHECK(gzapp::parseBoolean("off", value));
    CHECK(!value);
    CHECK(gzapp::parseBoolean("0", value));
    CHECK(!value);
    CHECK(!gzapp::parseBoolean("maybe", value));
}

TEST_CASE(config_split_whitespace) {
    const auto parts = gzapp::splitWhitespace("  0x0100\t0x01  \n 0x02 ");
    CHECK_EQ(parts.size(), 3);
    CHECK_STR_EQ(parts[0], "0x0100");
    CHECK_STR_EQ(parts[1], "0x01");
    CHECK_STR_EQ(parts[2], "0x02");
    CHECK(gzapp::splitWhitespace("   ").empty());
}

#ifdef GZAPP_SOURCE_DIR
TEST_CASE(config_example_file) {
    gzapp::Config config;
    std::string err;
    CHECK(gzapp::Config::parseFile(std::string(GZAPP_SOURCE_DIR) + "/config/app.ini", config,
                                   err));
    CHECK_STR_EQ(config.get("transport", "type"), "tcp");
    CHECK(config.has("reg.STREAM_EN", "offset"));

    gzapp::SensorSettings settings;
    std::vector<gzapp::SensorInitStep> init;
    std::map<std::uint32_t, gzapp::SensorParamDef> params;
    CHECK(gzapp::loadSensorConfig(config, settings, init, params, err));
    CHECK(settings.enabled);
    CHECK_EQ(params.size(), 2);
    CHECK(params.find(0x0002) != params.end());
    CHECK(params.find(0x0005) != params.end());
    CHECK_EQ(config.entries("sensor.init").size(), 4);
    CHECK_EQ(init.size(), 4);
}
#endif
#ifdef GZAPP_SOURCE_DIR
TEST_CASE(config_example_consistency) {
    gzapp::Config config;
    std::string err;
    CHECK(gzapp::Config::parseFile(std::string(GZAPP_SOURCE_DIR) + "/config/app.ini", config,
                                   err));

    std::map<std::string, long long> registerWidths;
    for (const auto& section : config.sections()) {
        if (section.rfind("reg.", 0) != 0) {
            continue;
        }
        const std::string name = section.substr(4);
        long long offset = 0;
        long long width = 0;
        CHECK(gzapp::parseInteger(config.get(section, "offset"), offset));
        CHECK(gzapp::parseInteger(config.get(section, "width"), width));
        if (width == 8 || width == 16 || width == 32) {
            width /= 8;
        }
        CHECK(width == 1 || width == 2 || width == 4);
        if (width > 0) {
            CHECK_EQ(offset % width, 0);
            registerWidths[name] = width;
        }
    }
    CHECK(!registerWidths.empty());

    for (const auto& section : config.sections()) {
        if (section.rfind("param.", 0) != 0) {
            continue;
        }
        const std::string target = gzapp::toLower(config.get(section, "target", "sensor"));
        if (target == "fpga") {
            const std::string name = config.get(section, "register");
            CHECK(!name.empty());
            CHECK(registerWidths.find(name) != registerWidths.end());
        } else if (target == "sensor") {
            CHECK(!config.get(section, "reg").empty());
        } else {
            CHECK(false);
        }
    }

    for (const char* key : {"stream_register", "trigger_register"}) {
        const std::string name = config.get("behavior", key, "");
        if (!name.empty()) {
            CHECK(registerWidths.find(name) != registerWidths.end());
        }
    }
}
#endif