// GlyphForge - GFS script language: expressions, templates, compiler.
#pragma once

#include "content.hpp"

#include <cstdint>
#include <expected>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace gf::game::script {

struct Value {
    enum class Kind { Number, Bool, String };

    Kind kind = Kind::Number;
    std::int64_t number = 0;
    bool boolean = false;
    std::string text;

    static Value number_value(std::int64_t value);
    static Value bool_value(bool value);
    static Value string_value(std::string value);

    std::int64_t as_number() const;
    bool as_bool() const;
    std::string to_text() const;
    bool operator==(const Value& other) const;
};

bool truthy(const Value& value);
std::string value_to_string(const Value& value);

struct Expr;
using ExprPtr = std::shared_ptr<const Expr>;

// Runtime variable environment. Session implements this.
class EvalContext {
public:
    virtual ~EvalContext() = default;
    virtual Value get_variable(std::string_view path) const = 0;
    virtual void set_variable(std::string_view path, const Value& value) = 0;
    // Used by the random(min, max) expression function. Session overrides it
    // with its seeded RNG; the default keeps tests deterministic.
    virtual std::int64_t random_int(std::int64_t /*minimum*/,
                                    std::int64_t /*maximum*/) const {
        return 0;
    }
};

// Parses an expression. `source` is a single-line expression; errors mention a
// 1-based column.
std::expected<ExprPtr, std::string> parse_expression(std::string_view source);
Value evaluate(const Expr& expr, const EvalContext& context);

struct TextSegment {
    std::string literal; // used when expression == nullptr
    ExprPtr expression;
};

// Text with {expression} interpolation. `{{` and `}}` are literal braces.
struct TextTemplate {
    std::vector<TextSegment> segments;

    std::string render(const EvalContext& context) const;
    bool empty() const { return segments.empty(); }
};

// `raw` is already unescaped string content (no surrounding quotes).
std::expected<TextTemplate, std::string> parse_text(std::string_view raw);

enum class Op : std::uint8_t {
    Say,
    Choice,
    Jump,
    Call,
    Return,
    Set,
    Give,
    Take,
    Heal,
    Restore,
    Wait,
    Warp,
    Music,
    Battle,
    EndGame,
    Notify,
    Exec,
    ReadFile,
    WriteFile,
    Achievement,
    SetClass,
    LearnSkill,
    GainSkillPoints,
    Equip,
    Unequip,
    Join,
    Leave,
    // internal control flow
    IfFalse,
    Goto,
};

struct ChoiceOption {
    std::string label;
    std::string target;
    int line = 0;
};

struct Instruction {
    Op op = Op::Notify;
    int line = 0;

    std::string speaker; // Say
    TextTemplate text;   // Say / Notify / EndGame / Exec / WriteFile / read path
    TextTemplate prompt; // Choice
    std::vector<ChoiceOption> options;

    std::string target; // jump label, call path, set target, item/enemy/map/music
    std::string text2;  // write_file path (unused, kept for clarity)
    TextTemplate content; // write_file content
    TextTemplate path;    // read_file / write_file path
    TextTemplate command; // exec command
    std::string read_target; // read_file destination variable

    ExprPtr expression; // set value, counts, wait, heal, restore, condition
    int number = 0;     // warp x
    int number2 = 0;    // warp y
    Facing facing = Facing::Down;
    int jump_target = -1; // internal branch destination
};

struct Program {
    std::string path;
    std::vector<Instruction> code;
    std::map<std::string, int, std::less<>> labels;
};

using ProgramPtr = std::shared_ptr<const Program>;

// Compiles one script and validates every reference/permission against the
// package. Errors are "path:line: message".
std::expected<ProgramPtr, std::string> compile(const Package& package,
                                               std::string_view path,
                                               std::string_view source);

// Compiles every scripts/*.gfs file in the package, joining errors.
std::expected<std::map<std::string, ProgramPtr, std::less<>>, std::string>
compile_all(const Package& package);

// True when `path` is a valid assignment target (player stat, flag.*, var.*).
bool is_set_target(std::string_view path);

} // namespace gf::game::script
