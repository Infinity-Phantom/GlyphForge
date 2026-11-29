#include "game/script.hpp"

#include <map>
#include <string>
#include <string_view>

#include "framework.hpp"

namespace {

class TestContext : public gf::game::script::EvalContext {
public:
    gf::game::script::Value get_variable(std::string_view path) const override {
        const auto found = values.find(path);
        if (found != values.end()) {
            return found->second;
        }
        return gf::game::script::Value::number_value(0);
    }
    void set_variable(std::string_view path,
                      const gf::game::script::Value& value) override {
        values[std::string(path)] = value;
    }

    std::map<std::string, gf::game::script::Value, std::less<>> values;
};

gf::game::script::Value evaluate_source(std::string_view source,
                                        TestContext& context) {
    const auto expression = gf::game::script::parse_expression(source);
    if (!expression) {
        gftest::fail(__FILE__, __LINE__,
                     std::string("failed to parse expression: ") +
                         expression.error());
    }
    return gf::game::script::evaluate(**expression, context);
}

gf::game::Package load_package(const char* path) {
    auto package = gf::game::Package::load(path);
    if (!package) {
        gftest::fail(__FILE__, __LINE__,
                     std::string("failed to load package ") + path + ":\n" +
                         package.error());
    }
    return std::move(*package);
}

} // namespace

GF_TEST(script_expression_arithmetic_and_precedence) {
    TestContext context;
    GF_CHECK_EQ(evaluate_source("1 + 2 * 3", context).as_number(), 7);
    GF_CHECK_EQ(evaluate_source("(1 + 2) * 3", context).as_number(), 9);
    GF_CHECK_EQ(evaluate_source("10 / 3", context).as_number(), 3);
    GF_CHECK_EQ(evaluate_source("10 % 3", context).as_number(), 1);
    GF_CHECK_EQ(evaluate_source("-5 + 2", context).as_number(), -3);
    GF_CHECK_EQ(evaluate_source("5 / 0", context).as_number(), 0);
    GF_CHECK_EQ(evaluate_source("5 % 0", context).as_number(), 0);
}

GF_TEST(script_expression_comparison_and_logic) {
    TestContext context;
    context.values["gold"] = gf::game::script::Value::number_value(12);
    context.values["name"] = gf::game::script::Value::string_value("Maeve");
    GF_CHECK(evaluate_source("gold >= 10", context).as_bool());
    GF_CHECK(!evaluate_source("gold > 20", context).as_bool());
    GF_CHECK(evaluate_source("gold == 12 and not (gold < 5)", context).as_bool());
    GF_CHECK(evaluate_source("flag.x or true", context).as_bool());
    GF_CHECK(evaluate_source("name == \"Maeve\"", context).as_bool());
    GF_CHECK(evaluate_source("\"abc\" < \"abd\"", context).as_bool());
    GF_CHECK_EQ(evaluate_source("\"a\" + \"b\"", context).to_text(),
                std::string("ab"));
}

GF_TEST(script_text_template_interpolation) {
    TestContext context;
    context.values["gold"] = gf::game::script::Value::number_value(42);
    context.values["name"] = gf::game::script::Value::string_value("Aria");
    const auto template_text =
        gf::game::script::parse_text("{name} has {gold} gold, {{braces}}!");
    GF_CHECK(template_text.has_value());
    if (!template_text) {
        gftest::fail(__FILE__, __LINE__, template_text.error());
    }
    GF_CHECK_EQ(template_text->render(context),
                std::string("Aria has 42 gold, {braces}!"));
}

GF_TEST(script_text_template_rejects_bad_expression) {
    const auto template_text = gf::game::script::parse_text("{1 +}");
    GF_CHECK(!template_text.has_value());
    const auto unclosed = gf::game::script::parse_text("{gold");
    GF_CHECK(!unclosed.has_value());
}

GF_TEST(script_compile_valid_script) {
    const auto package = load_package("games/tutorial.zip");
    const std::string source =
        "# a small valid script\n"
        "::start\n"
        "if flag.intro_seen\n"
        "  say \"Narrator\" \"Welcome back, {name}.\"\n"
        "else\n"
        "  set flag.intro_seen = true\n"
        "end\n"
        "choice \"Continue?\"\n"
        "  option \"Yes\" -> start\n"
        "  option \"No\" -> stop\n"
        "endchoice\n"
        "give potion 2\n"
        "wait 10\n"
        "notify \"Done\"\n"
        "::stop\n"
        "return\n";
    const auto program =
        gf::game::script::compile(package, "scripts/generated.gfs", source);
    GF_CHECK(program.has_value());
    if (!program) {
        gftest::fail(__FILE__, __LINE__, program.error());
    }
    GF_CHECK((*program)->labels.contains("start"));
    GF_CHECK((*program)->labels.contains("stop"));
    GF_CHECK(!(*program)->code.empty());
}

GF_TEST(script_accepts_utf8_bom) {
    const auto package = load_package("games/tutorial.zip");
    const std::string source = "\xEF\xBB\xBF" "say \"Narrator\" \"BOM accepted\"\n";
    const auto program =
        gf::game::script::compile(package, "scripts/bom.gfs", source);
    GF_CHECK(program.has_value());
    if (!program) {
        gftest::fail(__FILE__, __LINE__, program.error());
    }
}

GF_TEST(script_compile_rejects_unknown_command) {
    const auto package = load_package("games/tutorial.zip");
    const auto program = gf::game::script::compile(
        package, "scripts/bad.gfs", "teleport 1 2\n");
    GF_CHECK(!program.has_value());
    GF_CHECK(program.error().find("unknown command") != std::string::npos);
}

GF_TEST(script_compile_rejects_missing_label) {
    const auto package = load_package("games/tutorial.zip");
    const auto program =
        gf::game::script::compile(package, "scripts/bad.gfs", "jump nowhere\n");
    GF_CHECK(!program.has_value());
    GF_CHECK(program.error().find("does not exist") != std::string::npos);
}

GF_TEST(script_compile_rejects_unclosed_block) {
    const auto package = load_package("games/tutorial.zip");
    const auto program = gf::game::script::compile(
        package, "scripts/bad.gfs", "if gold > 0\nsay \"hi\"\n");
    GF_CHECK(!program.has_value());
    GF_CHECK(program.error().find("unclosed") != std::string::npos);
}

GF_TEST(script_compile_enforces_exec_permission) {
    const auto safe_package = load_package("games/tutorial.zip");
    const auto blocked = gf::game::script::compile(
        safe_package, "scripts/exec.gfs", "exec \"echo hi\"\n");
    GF_CHECK(!blocked.has_value());
    GF_CHECK(blocked.error().find("permissions.exec") != std::string::npos);

    const auto dangerous_package = load_package("games/emberfall.zip");
    const auto allowed = gf::game::script::compile(
        dangerous_package, "scripts/exec.gfs", "exec \"echo hi\"\n");
    GF_CHECK(allowed.has_value());
}

GF_TEST(script_compile_rejects_unknown_variable) {
    const auto package = load_package("games/tutorial.zip");
    const auto bad_template = gf::game::script::compile(
        package, "scripts/bad.gfs", "say \"Narrator\" \"Gold: {goldd}\"\n");
    GF_CHECK(!bad_template.has_value());
    GF_CHECK(bad_template.error().find("unknown variable") != std::string::npos);

    const auto bad_condition = gf::game::script::compile(
        package, "scripts/bad.gfs", "if goldd\nend\n");
    GF_CHECK(!bad_condition.has_value());
    GF_CHECK(bad_condition.error().find("unknown variable") !=
             std::string::npos);

    const auto bad_flag_path = gf::game::script::compile(
        package, "scripts/bad.gfs", "if flag.\nend\n");
    GF_CHECK(!bad_flag_path.has_value());
}

GF_TEST(script_compile_rejects_unknown_references) {
    const auto package = load_package("games/tutorial.zip");
    const auto missing_item = gf::game::script::compile(
        package, "scripts/bad.gfs", "give no_such_item 1\n");
    GF_CHECK(!missing_item.has_value());
    GF_CHECK(missing_item.error().find("unknown item") != std::string::npos);

    const auto missing_enemy = gf::game::script::compile(
        package, "scripts/bad.gfs", "battle no_such_enemy\n");
    GF_CHECK(!missing_enemy.has_value());

    const auto missing_map =
        gf::game::script::compile(package, "scripts/bad.gfs", "warp nowhere 1 1\n");
    GF_CHECK(!missing_map.has_value());

    const auto missing_music =
        gf::game::script::compile(package, "scripts/bad.gfs", "music nope\n");
    GF_CHECK(!missing_music.has_value());
}

GF_TEST(script_set_target_validation) {
    using gf::game::script::is_set_target;
    GF_CHECK(is_set_target("hp"));
    GF_CHECK(is_set_target("gold"));
    GF_CHECK(is_set_target("name"));
    GF_CHECK(is_set_target("player.atk"));
    GF_CHECK(is_set_target("flag.quest_started"));
    GF_CHECK(is_set_target("var.counter"));
    GF_CHECK(!is_set_target("max_hp"));
    GF_CHECK(!is_set_target("battle.result"));
    GF_CHECK(!is_set_target("flag."));
    GF_CHECK(!is_set_target("flag.Bad-Key"));
}
