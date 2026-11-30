#include "script.hpp"

#include <algorithm>
#include <charconv>
#include <cstdint>
#include <format>
#include <limits>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/utf8.hpp"

namespace gf::game::script {

// ---------------------------------------------------------------------------
// Values
// ---------------------------------------------------------------------------

Value Value::number_value(std::int64_t value) {
    Value result;
    result.kind = Kind::Number;
    result.number = value;
    return result;
}

Value Value::bool_value(bool value) {
    Value result;
    result.kind = Kind::Bool;
    result.boolean = value;
    return result;
}

Value Value::string_value(std::string value) {
    Value result;
    result.kind = Kind::String;
    result.text = std::move(value);
    return result;
}

std::int64_t Value::as_number() const {
    switch (kind) {
    case Kind::Number:
        return number;
    case Kind::Bool:
        return boolean ? 1 : 0;
    case Kind::String:
        return 0;
    }
    return 0;
}

bool Value::as_bool() const {
    return truthy(*this);
}

std::string Value::to_text() const {
    switch (kind) {
    case Kind::Number:
        return std::to_string(number);
    case Kind::Bool:
        return boolean ? "true" : "false";
    case Kind::String:
        return text;
    }
    return {};
}

bool Value::operator==(const Value& other) const {
    if (kind == Kind::String || other.kind == Kind::String) {
        return to_text() == other.to_text();
    }
    if (kind == Kind::Bool && other.kind == Kind::Bool) {
        return boolean == other.boolean;
    }
    return as_number() == other.as_number();
}

bool truthy(const Value& value) {
    switch (value.kind) {
    case Value::Kind::Number:
        return value.number != 0;
    case Value::Kind::Bool:
        return value.boolean;
    case Value::Kind::String:
        return !value.text.empty();
    }
    return false;
}

std::string value_to_string(const Value& value) {
    return value.to_text();
}

// ---------------------------------------------------------------------------
// Expressions
// ---------------------------------------------------------------------------

struct Expr {
    enum class Kind { Number, Bool, String, Variable, Unary, Binary, Call };
    enum class UnaryOp { Negate, Not };
    enum class BinaryOp {
        Or,
        And,
        Eq,
        Ne,
        Lt,
        Le,
        Gt,
        Ge,
        Add,
        Sub,
        Mul,
        Div,
        Mod,
    };

    Kind kind = Kind::Number;
    std::int64_t number = 0;
    bool boolean = false;
    std::string text;
    std::string variable;
    UnaryOp unary = UnaryOp::Negate;
    BinaryOp binary = BinaryOp::Add;
    ExprPtr left;
    ExprPtr right;
    std::string function;            // Call
    std::vector<ExprPtr> arguments;  // Call
};

namespace {

struct Token {
    enum class Kind { End, Number, String, Ident, Symbol };
    Kind kind = Kind::End;
    std::int64_t number = 0;
    std::string text;
    std::size_t column = 1;
};

std::expected<std::vector<Token>, std::string> tokenize_expression(
    std::string_view source) {
    std::vector<Token> tokens;
    std::size_t i = 0;
    auto push = [&](Token token, std::size_t column) {
        token.column = column + 1;
        tokens.push_back(std::move(token));
    };
    while (i < source.size()) {
        const char ch = source[i];
        if (ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n') {
            ++i;
            continue;
        }
        const std::size_t start = i;
        if (ch >= '0' && ch <= '9') {
            while (i < source.size() && source[i] >= '0' && source[i] <= '9') {
                ++i;
            }
            std::int64_t value = 0;
            const auto [ptr, error] =
                std::from_chars(source.data() + start, source.data() + i, value);
            if (error != std::errc() || ptr != source.data() + i) {
                return std::unexpected(std::format(
                    "invalid number at column {}", start + 1));
            }
            Token token;
            token.kind = Token::Kind::Number;
            token.number = value;
            push(std::move(token), start);
            continue;
        }
        if ((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') ||
            ch == '_') {
            ++i;
            while (i < source.size()) {
                const char c = source[i];
                if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                    (c >= '0' && c <= '9') || c == '_' || c == '.') {
                    ++i;
                } else {
                    break;
                }
            }
            Token token;
            token.kind = Token::Kind::Ident;
            token.text = std::string(source.substr(start, i - start));
            push(std::move(token), start);
            continue;
        }
        if (ch == '"') {
            ++i;
            std::string text;
            bool closed = false;
            while (i < source.size()) {
                const char c = source[i];
                if (c == '"') {
                    ++i;
                    closed = true;
                    break;
                }
                if (c == '\\') {
                    if (i + 1 >= source.size()) {
                        break;
                    }
                    const char escaped = source[i + 1];
                    switch (escaped) {
                    case '"':
                        text.push_back('"');
                        break;
                    case '\\':
                        text.push_back('\\');
                        break;
                    case 'n':
                        text.push_back('\n');
                        break;
                    case 't':
                        text.push_back('\t');
                        break;
                    case 'r':
                        text.push_back('\r');
                        break;
                    default:
                        return std::unexpected(std::format(
                            "unknown escape \\{} at column {}", escaped,
                            i + 1));
                    }
                    i += 2;
                    continue;
                }
                text.push_back(c);
                ++i;
            }
            if (!closed) {
                return std::unexpected(std::format(
                    "unterminated string starting at column {}", start + 1));
            }
            Token token;
            token.kind = Token::Kind::String;
            token.text = std::move(text);
            push(std::move(token), start);
            continue;
        }
        auto symbol = [&](std::string_view text) {
            Token token;
            token.kind = Token::Kind::Symbol;
            token.text = std::string(text);
            push(std::move(token), start);
            i += text.size();
        };
        if (i + 1 < source.size()) {
            const std::string_view two = source.substr(i, 2);
            if (two == "==" || two == "!=" || two == "<=" || two == ">=") {
                symbol(two);
                continue;
            }
        }
        if (ch == '(' || ch == ')' || ch == '+' || ch == '-' || ch == '*' ||
            ch == '/' || ch == '%' || ch == '<' || ch == '>' || ch == ',') {
            symbol(std::string(1, ch));
            continue;
        }
        return std::unexpected(
            std::format("unexpected character '{}' at column {}", ch, i + 1));
    }
    Token end;
    end.kind = Token::Kind::End;
    end.column = source.size() + 1;
    tokens.push_back(std::move(end));
    return tokens;
}

class ExprParser {
public:
    explicit ExprParser(std::vector<Token> tokens)
        : tokens_(std::move(tokens)) {}

    std::expected<ExprPtr, std::string> parse() {
        ExprPtr result = parse_or();
        if (!result) {
            return std::unexpected(error_);
        }
        if (!at_end()) {
            if (error_.empty()) {
                error_ = std::format("unexpected token at column {}",
                                     current().column);
            }
            return std::unexpected(error_);
        }
        return result;
    }

private:
    const Token& current() const { return tokens_[index_]; }
    bool at_end() const { return current().kind == Token::Kind::End; }
    bool check_symbol(std::string_view text) const {
        return !at_end() && current().kind == Token::Kind::Symbol &&
               current().text == text;
    }
    bool check_ident(std::string_view text) const {
        return !at_end() && current().kind == Token::Kind::Ident &&
               current().text == text;
    }
    bool match_symbol(std::string_view text) {
        if (!check_symbol(text)) {
            return false;
        }
        ++index_;
        return true;
    }
    bool match_ident(std::string_view text) {
        if (!check_ident(text)) {
            return false;
        }
        ++index_;
        return true;
    }

    ExprPtr make_binary(Expr::BinaryOp op, ExprPtr left, ExprPtr right) {
        auto expr = std::make_shared<Expr>();
        expr->kind = Expr::Kind::Binary;
        expr->binary = op;
        expr->left = std::move(left);
        expr->right = std::move(right);
        return expr;
    }

    ExprPtr parse_or() {
        ExprPtr left = parse_and();
        while (left && match_ident("or")) {
            ExprPtr right = parse_and();
            if (!right) {
                return nullptr;
            }
            left = make_binary(Expr::BinaryOp::Or, std::move(left),
                               std::move(right));
        }
        return left;
    }

    ExprPtr parse_and() {
        ExprPtr left = parse_not();
        while (left && match_ident("and")) {
            ExprPtr right = parse_not();
            if (!right) {
                return nullptr;
            }
            left = make_binary(Expr::BinaryOp::And, std::move(left),
                               std::move(right));
        }
        return left;
    }

    ExprPtr parse_not() {
        if (match_ident("not")) {
            ExprPtr operand = parse_not();
            if (!operand) {
                return nullptr;
            }
            auto expr = std::make_shared<Expr>();
            expr->kind = Expr::Kind::Unary;
            expr->unary = Expr::UnaryOp::Not;
            expr->left = std::move(operand);
            return expr;
        }
        return parse_comparison();
    }

    ExprPtr parse_comparison() {
        ExprPtr left = parse_sum();
        while (left) {
            std::optional<Expr::BinaryOp> op;
            if (match_symbol("==")) {
                op = Expr::BinaryOp::Eq;
            } else if (match_symbol("!=")) {
                op = Expr::BinaryOp::Ne;
            } else if (match_symbol("<=")) {
                op = Expr::BinaryOp::Le;
            } else if (match_symbol(">=")) {
                op = Expr::BinaryOp::Ge;
            } else if (match_symbol("<")) {
                op = Expr::BinaryOp::Lt;
            } else if (match_symbol(">")) {
                op = Expr::BinaryOp::Gt;
            }
            if (!op) {
                break;
            }
            ExprPtr right = parse_sum();
            if (!right) {
                return nullptr;
            }
            left = make_binary(*op, std::move(left), std::move(right));
        }
        return left;
    }

    ExprPtr parse_sum() {
        ExprPtr left = parse_product();
        while (left) {
            if (match_symbol("+")) {
                ExprPtr right = parse_product();
                if (!right) {
                    return nullptr;
                }
                left = make_binary(Expr::BinaryOp::Add, std::move(left),
                                   std::move(right));
            } else if (match_symbol("-")) {
                ExprPtr right = parse_product();
                if (!right) {
                    return nullptr;
                }
                left = make_binary(Expr::BinaryOp::Sub, std::move(left),
                                   std::move(right));
            } else {
                break;
            }
        }
        return left;
    }

    ExprPtr parse_product() {
        ExprPtr left = parse_unary();
        while (left) {
            if (match_symbol("*")) {
                ExprPtr right = parse_unary();
                if (!right) {
                    return nullptr;
                }
                left = make_binary(Expr::BinaryOp::Mul, std::move(left),
                                   std::move(right));
            } else if (match_symbol("/")) {
                ExprPtr right = parse_unary();
                if (!right) {
                    return nullptr;
                }
                left = make_binary(Expr::BinaryOp::Div, std::move(left),
                                   std::move(right));
            } else if (match_symbol("%")) {
                ExprPtr right = parse_unary();
                if (!right) {
                    return nullptr;
                }
                left = make_binary(Expr::BinaryOp::Mod, std::move(left),
                                   std::move(right));
            } else {
                break;
            }
        }
        return left;
    }

    ExprPtr parse_unary() {
        if (match_symbol("-")) {
            ExprPtr operand = parse_unary();
            if (!operand) {
                return nullptr;
            }
            auto expr = std::make_shared<Expr>();
            expr->kind = Expr::Kind::Unary;
            expr->unary = Expr::UnaryOp::Negate;
            expr->left = std::move(operand);
            return expr;
        }
        return parse_primary();
    }

    ExprPtr parse_primary() {
        if (at_end()) {
            error_ = std::format("unexpected end of expression");
            return nullptr;
        }
        const Token& token = current();
        if (token.kind == Token::Kind::Number) {
            auto expr = std::make_shared<Expr>();
            expr->kind = Expr::Kind::Number;
            expr->number = token.number;
            ++index_;
            return expr;
        }
        if (token.kind == Token::Kind::String) {
            auto expr = std::make_shared<Expr>();
            expr->kind = Expr::Kind::String;
            expr->text = token.text;
            ++index_;
            return expr;
        }
        if (token.kind == Token::Kind::Ident) {
            if (token.text == "true" || token.text == "false") {
                auto expr = std::make_shared<Expr>();
                expr->kind = Expr::Kind::Bool;
                expr->boolean = token.text == "true";
                ++index_;
                return expr;
            }
            const bool is_call =
                index_ + 1 < tokens_.size() &&
                tokens_[index_ + 1].kind == Token::Kind::Symbol &&
                tokens_[index_ + 1].text == "(";
            if (!is_call) {
                auto expr = std::make_shared<Expr>();
                expr->kind = Expr::Kind::Variable;
                expr->variable = token.text;
                ++index_;
                return expr;
            }
            auto call = std::make_shared<Expr>();
            call->kind = Expr::Kind::Call;
            call->function = token.text;
            ++index_; // identifier
            ++index_; // '('
            if (match_symbol(")")) {
                error_ = std::format("{}() needs arguments", call->function);
                return nullptr;
            }
            for (;;) {
                ExprPtr argument = parse_or();
                if (!argument) {
                    return nullptr;
                }
                call->arguments.push_back(std::move(argument));
                if (match_symbol(",")) {
                    continue;
                }
                if (!match_symbol(")")) {
                    error_ = std::format("expected ',' or ')' at column {}",
                                         current().column);
                    return nullptr;
                }
                break;
            }
            if (call->function != "random") {
                error_ = std::format("unknown function \"{}\"",
                                     call->function);
                return nullptr;
            }
            if (call->arguments.size() != 2) {
                error_ = "random(min, max) takes exactly two arguments";
                return nullptr;
            }
            return call;
        }
        if (token.kind == Token::Kind::Symbol && token.text == "(") {
            ++index_;
            ExprPtr inner = parse_or();
            if (!inner) {
                return nullptr;
            }
            if (!match_symbol(")")) {
                error_ = std::format("expected ')' at column {}",
                                     current().column);
                return nullptr;
            }
            return inner;
        }
        error_ = std::format("unexpected token at column {}", token.column);
        return nullptr;
    }

    std::vector<Token> tokens_;
    std::size_t index_ = 0;
    std::string error_;
};

Value evaluate_binary(Expr::BinaryOp op, const Value& left,
                      const Value& right) {
    switch (op) {
    case Expr::BinaryOp::Or:
        return Value::bool_value(truthy(left) || truthy(right));
    case Expr::BinaryOp::And:
        return Value::bool_value(truthy(left) && truthy(right));
    case Expr::BinaryOp::Eq:
        return Value::bool_value(left == right);
    case Expr::BinaryOp::Ne:
        return Value::bool_value(!(left == right));
    case Expr::BinaryOp::Lt:
        if (left.kind == Value::Kind::String ||
            right.kind == Value::Kind::String) {
            return Value::bool_value(left.to_text() < right.to_text());
        }
        return Value::bool_value(left.as_number() < right.as_number());
    case Expr::BinaryOp::Le:
        if (left.kind == Value::Kind::String ||
            right.kind == Value::Kind::String) {
            return Value::bool_value(left.to_text() <= right.to_text());
        }
        return Value::bool_value(left.as_number() <= right.as_number());
    case Expr::BinaryOp::Gt:
        if (left.kind == Value::Kind::String ||
            right.kind == Value::Kind::String) {
            return Value::bool_value(left.to_text() > right.to_text());
        }
        return Value::bool_value(left.as_number() > right.as_number());
    case Expr::BinaryOp::Ge:
        if (left.kind == Value::Kind::String ||
            right.kind == Value::Kind::String) {
            return Value::bool_value(left.to_text() >= right.to_text());
        }
        return Value::bool_value(left.as_number() >= right.as_number());
    case Expr::BinaryOp::Add:
        if (left.kind == Value::Kind::String ||
            right.kind == Value::Kind::String) {
            return Value::string_value(left.to_text() + right.to_text());
        }
        return Value::number_value(left.as_number() + right.as_number());
    case Expr::BinaryOp::Sub:
        return Value::number_value(left.as_number() - right.as_number());
    case Expr::BinaryOp::Mul:
        return Value::number_value(left.as_number() * right.as_number());
    case Expr::BinaryOp::Div: {
        const std::int64_t divisor = right.as_number();
        if (divisor == 0) {
            return Value::number_value(0);
        }
        return Value::number_value(left.as_number() / divisor);
    }
    case Expr::BinaryOp::Mod: {
        const std::int64_t divisor = right.as_number();
        if (divisor == 0) {
            return Value::number_value(0);
        }
        return Value::number_value(left.as_number() % divisor);
    }
    }
    return Value::number_value(0);
}

} // namespace

std::expected<ExprPtr, std::string> parse_expression(std::string_view source) {
    auto tokens = tokenize_expression(source);
    if (!tokens) {
        return std::unexpected(tokens.error());
    }
    ExprParser parser(std::move(*tokens));
    return parser.parse();
}

Value evaluate(const Expr& expr, const EvalContext& context) {
    switch (expr.kind) {
    case Expr::Kind::Number:
        return Value::number_value(expr.number);
    case Expr::Kind::Bool:
        return Value::bool_value(expr.boolean);
    case Expr::Kind::String:
        return Value::string_value(expr.text);
    case Expr::Kind::Variable:
        return context.get_variable(expr.variable);
    case Expr::Kind::Unary: {
        const Value operand = expr.left ? evaluate(*expr.left, context)
                                        : Value::number_value(0);
        if (expr.unary == Expr::UnaryOp::Not) {
            return Value::bool_value(!truthy(operand));
        }
        return Value::number_value(-operand.as_number());
    }
    case Expr::Kind::Binary: {
        const Value left =
            expr.left ? evaluate(*expr.left, context) : Value::number_value(0);
        if (expr.binary == Expr::BinaryOp::And && !truthy(left)) {
            return Value::bool_value(false);
        }
        if (expr.binary == Expr::BinaryOp::Or && truthy(left)) {
            return Value::bool_value(true);
        }
        const Value right =
            expr.right ? evaluate(*expr.right, context) : Value::number_value(0);
        return evaluate_binary(expr.binary, left, right);
    }
    case Expr::Kind::Call: {
        if (expr.function == "random" && expr.arguments.size() == 2) {
            std::int64_t minimum =
                evaluate(*expr.arguments[0], context).as_number();
            std::int64_t maximum =
                evaluate(*expr.arguments[1], context).as_number();
            if (minimum > maximum) {
                std::swap(minimum, maximum);
            }
            return Value::number_value(context.random_int(minimum, maximum));
        }
        return Value::number_value(0);
    }
    }
    return Value::number_value(0);
}

// ---------------------------------------------------------------------------
// Text templates
// ---------------------------------------------------------------------------

std::string TextTemplate::render(const EvalContext& context) const {
    std::string result;
    for (const auto& segment : segments) {
        if (segment.expression) {
            result += evaluate(*segment.expression, context).to_text();
        } else {
            result += segment.literal;
        }
    }
    return result;
}

std::expected<TextTemplate, std::string> parse_text(std::string_view raw) {
    TextTemplate result;
    std::string literal;
    std::size_t i = 0;
    auto flush = [&]() {
        if (!literal.empty()) {
            result.segments.push_back(TextSegment{std::move(literal), nullptr});
            literal.clear();
        }
    };
    while (i < raw.size()) {
        const char ch = raw[i];
        if (ch == '{') {
            if (i + 1 < raw.size() && raw[i + 1] == '{') {
                literal.push_back('{');
                i += 2;
                continue;
            }
            // Find the matching '}' while respecting quoted strings.
            std::size_t end = i + 1;
            bool in_string = false;
            bool found = false;
            while (end < raw.size()) {
                const char c = raw[end];
                if (in_string) {
                    if (c == '\\' && end + 1 < raw.size()) {
                        end += 2;
                        continue;
                    }
                    if (c == '"') {
                        in_string = false;
                    }
                    ++end;
                    continue;
                }
                if (c == '"') {
                    in_string = true;
                    ++end;
                    continue;
                }
                if (c == '}') {
                    found = true;
                    break;
                }
                ++end;
            }
            if (!found) {
                return std::unexpected(
                    "unclosed '{' in text template (use {{ for a literal brace)");
            }
            const std::string_view inner =
                raw.substr(i + 1, end - i - 1);
            if (inner.find('\n') != std::string_view::npos) {
                return std::unexpected(
                    "expressions inside {} must stay on one line");
            }
            auto expression = parse_expression(inner);
            if (!expression) {
                return std::unexpected(std::format(
                    "invalid expression in text template: {}",
                    expression.error()));
            }
            flush();
            result.segments.push_back(
                TextSegment{std::string(), std::move(*expression)});
            i = end + 1;
            continue;
        }
        if (ch == '}' && i + 1 < raw.size() && raw[i + 1] == '}') {
            literal.push_back('}');
            i += 2;
            continue;
        }
        literal.push_back(ch);
        ++i;
    }
    flush();
    return result;
}

bool is_set_target(std::string_view path) {
    static constexpr std::string_view kStats[] = {
        "hp", "mp", "gold", "atk", "def", "level", "xp", "name"};
    for (const auto stat : kStats) {
        if (path == stat) {
            return true;
        }
    }
    for (const auto stat : kStats) {
        if (path.starts_with("player.") && path.substr(7) == stat) {
            return true;
        }
    }
    auto scoped = [&](std::string_view prefix) {
        if (!path.starts_with(prefix)) {
            return false;
        }
        return is_slug(path.substr(prefix.size()));
    };
    return scoped("flag.") || scoped("var.");
}

// ---------------------------------------------------------------------------
// Compiler
// ---------------------------------------------------------------------------

namespace {

bool is_player_stat(std::string_view name) {
    static constexpr std::string_view kStats[] = {
        "hp", "max_hp", "mp", "max_mp", "atk", "def", "speed", "gold",
        "level", "xp", "name"};
    return std::find(std::begin(kStats), std::end(kStats), name) !=
           std::end(kStats);
}

// Returns the offending path for an unknown variable used in an expression, or
// an empty string when the expression is valid. This catches author typos at
// scenario load time instead of silently evaluating them to zero.
std::string unknown_variable(const Expr& expr) {
    switch (expr.kind) {
    case Expr::Kind::Variable: {
        const std::string_view path = expr.variable;
        static constexpr std::string_view kGlobals[] = {
            "hp",  "max_hp", "mp",   "max_mp", "atk", "def", "speed",
            "gold", "level", "xp",   "name", "map",    "x",   "y",   "os",
            "battle.result", "exec.exit", "fs.ok", "skill_points",
            "class", "party_size", "battle.rounds",
            "battle.damage_dealt", "battle.damage_taken"};
        if (std::find(std::begin(kGlobals), std::end(kGlobals), path) !=
            std::end(kGlobals)) {
            return {};
        }
        if (path.starts_with("player.")) {
            return is_player_stat(path.substr(7)) ? std::string{} : std::string(path);
        }
        if (path.starts_with("flag.")) {
            return gf::game::is_slug(path.substr(5)) ? std::string{}
                                                      : std::string(path);
        }
        if (path.starts_with("var.")) {
            return gf::game::is_slug(path.substr(4)) ? std::string{}
                                                      : std::string(path);
        }
        return std::string(path);
    }
    case Expr::Kind::Unary:
        return expr.left ? unknown_variable(*expr.left) : std::string{};
    case Expr::Kind::Binary: {
        if (expr.left) {
            if (std::string bad = unknown_variable(*expr.left); !bad.empty()) {
                return bad;
            }
        }
        if (expr.right) {
            return unknown_variable(*expr.right);
        }
        return {};
    }
    case Expr::Kind::Call: {
        for (const auto& argument : expr.arguments) {
            if (argument) {
                if (std::string bad = unknown_variable(*argument);
                    !bad.empty()) {
                    return bad;
                }
            }
        }
        return {};
    }
    default:
        return {};
    }
}

struct SourceLine {
    int number = 0;
    std::string text;
};

std::string strip_comment(std::string_view line) {
    bool in_string = false;
    std::string result;
    for (std::size_t i = 0; i < line.size(); ++i) {
        const char ch = line[i];
        if (in_string) {
            result.push_back(ch);
            if (ch == '\\' && i + 1 < line.size()) {
                result.push_back(line[++i]);
            } else if (ch == '"') {
                in_string = false;
            }
            continue;
        }
        if (ch == '"') {
            in_string = true;
            result.push_back(ch);
            continue;
        }
        if (ch == '#') {
            break;
        }
        result.push_back(ch);
    }
    const auto first = result.find_first_not_of(" \t\r");
    if (first == std::string::npos) {
        return {};
    }
    const auto last = result.find_last_not_of(" \t\r");
    return result.substr(first, last - first + 1);
}

std::vector<SourceLine> split_lines(std::string_view source) {
    std::vector<SourceLine> lines;
    std::size_t start = 0;
    int number = 1;
    while (start <= source.size()) {
        const std::size_t end = source.find('\n', start);
        const std::string_view raw =
            end == std::string_view::npos
                ? source.substr(start)
                : source.substr(start, end - start);
        std::string text = strip_comment(raw);
        if (!text.empty()) {
            lines.push_back(SourceLine{number, std::move(text)});
        }
        if (end == std::string_view::npos) {
            break;
        }
        start = end + 1;
        ++number;
    }
    return lines;
}

class Cursor {
public:
    explicit Cursor(std::string_view text) : text_(text) {}

    void skip_space() {
        while (pos_ < text_.size() &&
               (text_[pos_] == ' ' || text_[pos_] == '\t')) {
            ++pos_;
        }
    }
    bool at_end() {
        skip_space();
        return pos_ >= text_.size();
    }
    std::optional<std::string> word() {
        skip_space();
        if (pos_ >= text_.size()) {
            return std::nullopt;
        }
        const std::size_t start = pos_;
        while (pos_ < text_.size() && text_[pos_] != ' ' && text_[pos_] != '\t') {
            ++pos_;
        }
        return std::string(text_.substr(start, pos_ - start));
    }
    std::optional<std::string> quoted() {
        skip_space();
        if (pos_ >= text_.size() || text_[pos_] != '"') {
            error_ = "expected a quoted string";
            return std::nullopt;
        }
        ++pos_;
        std::string value;
        while (pos_ < text_.size()) {
            const char ch = text_[pos_];
            if (ch == '"') {
                ++pos_;
                return value;
            }
            if (ch == '\\') {
                if (pos_ + 1 >= text_.size()) {
                    error_ = "unterminated escape sequence";
                    return std::nullopt;
                }
                const char escaped = text_[pos_ + 1];
                switch (escaped) {
                case '"':
                    value.push_back('"');
                    break;
                case '\\':
                    value.push_back('\\');
                    break;
                case 'n':
                    value.push_back('\n');
                    break;
                case 't':
                    value.push_back('\t');
                    break;
                case 'r':
                    value.push_back('\r');
                    break;
                default:
                    error_ = std::format("unknown escape \\{}", escaped);
                    return std::nullopt;
                }
                pos_ += 2;
                continue;
            }
            value.push_back(ch);
            ++pos_;
        }
        error_ = "unterminated string literal";
        return std::nullopt;
    }
    bool literal(std::string_view expected) {
        skip_space();
        if (text_.substr(pos_, expected.size()) != expected) {
            return false;
        }
        pos_ += expected.size();
        return true;
    }
    char peek_char() {
        skip_space();
        return pos_ < text_.size() ? text_[pos_] : '\0';
    }
    std::string rest() {
        skip_space();
        if (pos_ >= text_.size()) {
            return {};
        }
        std::string result(text_.substr(pos_));
        pos_ = text_.size();
        return result;
    }
    const std::string& error() const { return error_; }

private:
    std::string_view text_;
    std::size_t pos_ = 0;
    std::string error_;
};

class Compiler {
public:
    Compiler(const Package& package, std::string path)
        : package_(package), path_(std::move(path)) {}

    std::expected<ProgramPtr, std::string> run(std::string_view source) {
        // Windows editors often save UTF-8 with a BOM; accept it in scripts.
        if (source.size() >= 3 &&
            static_cast<unsigned char>(source[0]) == 0xEF &&
            static_cast<unsigned char>(source[1]) == 0xBB &&
            static_cast<unsigned char>(source[2]) == 0xBF) {
            source.remove_prefix(3);
        }
        program_.path = path_;
        const auto lines = split_lines(source);
        for (const auto& line : lines) {
            if (!process_line(line)) {
                return std::unexpected(error_);
            }
        }
        if (!blocks_.empty()) {
            return std::unexpected(at(blocks_.back().line,
                                      "unclosed block (missing end/endchoice)"));
        }
        if (!resolve_labels()) {
            return std::unexpected(error_);
        }
        auto program = std::make_shared<Program>(std::move(program_));
        return ProgramPtr(std::move(program));
    }

private:
    struct Block {
        enum class Kind { If, Choice };
        Kind kind = Kind::If;
        std::size_t instruction = 0;
        int line = 0;
        bool has_else = false;
        std::vector<std::size_t> end_jumps;
    };

    std::string at(int line, std::string_view message) const {
        return std::format("{}:{}: {}", path_, line, message);
    }

    bool fail(int line, std::string_view message) {
        error_ = at(line, message);
        return false;
    }

    Instruction& code_at(std::size_t index) { return program_.code[index]; }

    std::size_t emit(Instruction instruction) {
        program_.code.push_back(std::move(instruction));
        return program_.code.size() - 1;
    }

    bool block_is_choice() const {
        return !blocks_.empty() && blocks_.back().kind == Block::Kind::Choice;
    }

    bool parse_expression_into(const std::string& text, ExprPtr& out,
                               int line) {
        const std::string trimmed = [&] {
            const auto first = text.find_first_not_of(" \t");
            const auto last = text.find_last_not_of(" \t");
            if (first == std::string::npos) {
                return std::string{};
            }
            return text.substr(first, last - first + 1);
        }();
        if (trimmed.empty()) {
            return fail(line, "expected an expression");
        }
        auto expression = parse_expression(trimmed);
        if (!expression) {
            return fail(line, std::format("invalid expression: {}",
                                          expression.error()));
        }
        if (const std::string bad = unknown_variable(**expression);
            !bad.empty()) {
            return fail(line, std::format("unknown variable \"{}\"", bad));
        }
        out = std::move(*expression);
        return true;
    }

    bool parse_template(const std::string& text, TextTemplate& out, int line,
                        std::string_view what) {
        auto parsed = parse_text(text);
        if (!parsed) {
            return fail(line, std::format("{}: {}", what, parsed.error()));
        }
        for (const auto& segment : parsed->segments) {
            if (segment.expression) {
                if (const std::string bad =
                        unknown_variable(*segment.expression);
                    !bad.empty()) {
                    return fail(
                        line, std::format("{}: unknown variable \"{}\"", what,
                                          bad));
                }
            }
        }
        out = std::move(*parsed);
        return true;
    }

    bool require_script(const std::string& path, int line) {
        if (!path.starts_with("scripts/") || !path.ends_with(".gfs")) {
            return fail(line, std::format(
                                  "script path must look like scripts/name.gfs "
                                  "(got \"{}\")",
                                  path));
        }
        if (!package_.script_source(path)) {
            return fail(line, std::format("script \"{}\" does not exist in the "
                                          "package",
                                          path));
        }
        return true;
    }

    bool validate_warp(const std::string& map_id, int x, int y, int line) {
        const MapDef* map = package_.find_map(map_id);
        if (!map) {
            return fail(line, std::format("warp: unknown map \"{}\"", map_id));
        }
        if (!map->in_bounds(x, y)) {
            return fail(line, std::format("warp: ({}, {}) is outside map \"{}\"",
                                          x, y, map_id));
        }
        if (!map->walkable(x, y)) {
            return fail(line, std::format("warp: ({}, {}) is a solid tile", x,
                                          y));
        }
        return true;
    }

    bool process_line(const SourceLine& source) {
        const std::string& line = source.text;
        if (line.starts_with("::")) {
            if (block_is_choice()) {
                return fail(source.number,
                            "labels are not allowed inside a choice block");
            }
            std::string name = line.substr(2);
            const auto first = name.find_first_not_of(" \t");
            const auto last = name.find_last_not_of(" \t");
            if (first == std::string::npos) {
                return fail(source.number, "empty label name");
            }
            name = name.substr(first, last - first + 1);
            if (!is_slug(name)) {
                return fail(source.number,
                            std::format("invalid label name \"{}\"", name));
            }
            if (program_.labels.contains(name)) {
                return fail(source.number,
                            std::format("duplicate label \"{}\"", name));
            }
            program_.labels.emplace(name, static_cast<int>(program_.code.size()));
            return true;
        }

        Cursor cursor(line);
        auto command = cursor.word();
        if (!command) {
            return true;
        }
        const std::string cmd = *command;
        const int line_number = source.number;

        // Choice block syntax.
        if (cmd == "option") {
            if (!block_is_choice()) {
                return fail(line_number, "option outside of a choice block");
            }
            auto label = cursor.quoted();
            if (!label) {
                return fail(line_number, cursor.error());
            }
            if (!cursor.literal("->")) {
                return fail(line_number, "expected '->' after option label");
            }
            auto target = cursor.word();
            if (!target) {
                return fail(line_number, "expected a target label after '->'");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after option target");
            }
            auto& instruction = code_at(blocks_.back().instruction);
            if (instruction.options.size() >= 4) {
                return fail(line_number,
                            "a choice can have at most 4 options");
            }
            instruction.options.push_back(
                ChoiceOption{*label, *target, line_number});
            return true;
        }
        if (cmd == "endchoice") {
            if (!block_is_choice()) {
                return fail(line_number, "endchoice without choice");
            }
            const auto& instruction = code_at(blocks_.back().instruction);
            if (instruction.options.empty()) {
                return fail(blocks_.back().line,
                            "a choice needs at least one option");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after endchoice");
            }
            blocks_.pop_back();
            return true;
        }

        // Conditional / block structure.
        if (cmd == "if") {
            if (block_is_choice()) {
                return fail(line_number,
                            "conditions are not allowed inside a choice block");
            }
            Instruction instruction;
            instruction.op = Op::IfFalse;
            instruction.line = line_number;
            if (!parse_expression_into(cursor.rest(), instruction.expression,
                                       line_number)) {
                return false;
            }
            const std::size_t index = emit(std::move(instruction));
            blocks_.push_back(Block{Block::Kind::If, index, line_number, false,
                                    {}});
            return true;
        }
        if (cmd == "elif") {
            if (blocks_.empty() || blocks_.back().kind != Block::Kind::If) {
                return fail(line_number, "elif without if");
            }
            if (blocks_.back().has_else) {
                return fail(line_number, "elif after else");
            }
            Instruction condition;
            condition.op = Op::IfFalse;
            condition.line = line_number;
            if (!parse_expression_into(cursor.rest(), condition.expression,
                                       line_number)) {
                return false;
            }
            Instruction jump;
            jump.op = Op::Goto;
            jump.line = line_number;
            const std::size_t jump_index = emit(std::move(jump));
            blocks_.back().end_jumps.push_back(jump_index);
            const std::size_t next_condition = program_.code.size();
            code_at(blocks_.back().instruction).jump_target =
                static_cast<int>(next_condition);
            const std::size_t index = emit(std::move(condition));
            blocks_.back().instruction = index;
            return true;
        }
        if (cmd == "else") {
            if (blocks_.empty() || blocks_.back().kind != Block::Kind::If) {
                return fail(line_number, "else without if");
            }
            if (blocks_.back().has_else) {
                return fail(line_number, "duplicate else");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after else");
            }
            Instruction jump;
            jump.op = Op::Goto;
            jump.line = line_number;
            const std::size_t jump_index = emit(std::move(jump));
            blocks_.back().end_jumps.push_back(jump_index);
            code_at(blocks_.back().instruction).jump_target =
                static_cast<int>(program_.code.size());
            blocks_.back().has_else = true;
            return true;
        }
        if (cmd == "end") {
            if (blocks_.empty() || blocks_.back().kind != Block::Kind::If) {
                return fail(line_number, "end without matching if");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after end");
            }
            auto& block = blocks_.back();
            if (!block.has_else) {
                code_at(block.instruction).jump_target =
                    static_cast<int>(program_.code.size());
            }
            for (const std::size_t jump : block.end_jumps) {
                code_at(jump).jump_target =
                    static_cast<int>(program_.code.size());
            }
            blocks_.pop_back();
            return true;
        }

        if (block_is_choice()) {
            return fail(line_number,
                        "only option and endchoice lines are allowed inside a "
                        "choice block");
        }

        Instruction instruction;
        instruction.line = line_number;

        if (cmd == "say") {
            auto first = cursor.quoted();
            if (!first) {
                return fail(line_number, cursor.error());
            }
            std::optional<std::string> second;
            if (!cursor.at_end()) {
                second = cursor.quoted();
                if (!second) {
                    return fail(line_number, cursor.error());
                }
            }
            if (!cursor.at_end()) {
                return fail(line_number, "too many arguments for say");
            }
            instruction.op = Op::Say;
            if (second) {
                instruction.speaker = *first;
                if (!parse_template(*second, instruction.text, line_number,
                                    "say text")) {
                    return false;
                }
            } else if (!parse_template(*first, instruction.text, line_number,
                                       "say text")) {
                return false;
            }
            if (instruction.text.segments.empty()) {
                instruction.text.segments.push_back(TextSegment{" ", nullptr});
            }
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "choice") {
            auto prompt = cursor.quoted();
            if (!prompt) {
                return fail(line_number, cursor.error());
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after choice prompt");
            }
            instruction.op = Op::Choice;
            if (!parse_template(*prompt, instruction.prompt, line_number,
                                "choice prompt")) {
                return false;
            }
            const std::size_t index = emit(std::move(instruction));
            blocks_.push_back(Block{Block::Kind::Choice, index, line_number,
                                    false, {}});
            return true;
        }
        if (cmd == "jump") {
            auto label = cursor.word();
            if (!label) {
                return fail(line_number, "jump needs a label");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after jump");
            }
            instruction.op = Op::Jump;
            instruction.target = *label;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "call") {
            auto path = cursor.quoted();
            if (!path) {
                return fail(line_number, cursor.error());
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after call");
            }
            if (!require_script(*path, line_number)) {
                return false;
            }
            instruction.op = Op::Call;
            instruction.target = *path;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "return") {
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after return");
            }
            instruction.op = Op::Return;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "set") {
            auto target = cursor.word();
            if (!target) {
                return fail(line_number, "set needs a variable name");
            }
            if (!is_set_target(*target)) {
                return fail(line_number,
                            std::format("invalid set target \"{}\"", *target));
            }
            if (cursor.peek_char() != '=') {
                return fail(line_number, "expected '=' after set target");
            }
            cursor.literal("=");
            instruction.op = Op::Set;
            instruction.target = *target;
            if (!parse_expression_into(cursor.rest(), instruction.expression,
                                       line_number)) {
                return false;
            }
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "give" || cmd == "take") {
            auto item = cursor.word();
            if (!item) {
                return fail(line_number, "item id expected");
            }
            if (!package_.find_item(*item)) {
                return fail(line_number,
                            std::format("unknown item \"{}\"", *item));
            }
            instruction.op = (cmd == "give") ? Op::Give : Op::Take;
            instruction.target = *item;
            const std::string count = cursor.rest();
            if (!count.empty()) {
                if (!parse_expression_into(count, instruction.expression,
                                           line_number)) {
                    return false;
                }
            }
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "heal" || cmd == "restore" || cmd == "wait") {
            instruction.op = (cmd == "heal")   ? Op::Heal
                             : (cmd == "restore") ? Op::Restore
                                                  : Op::Wait;
            if (!parse_expression_into(cursor.rest(), instruction.expression,
                                       line_number)) {
                return false;
            }
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "warp") {
            auto map = cursor.word();
            auto x_word = cursor.word();
            auto y_word = cursor.word();
            if (!map || !x_word || !y_word) {
                return fail(line_number,
                            "warp needs: <map_id> <x> <y> [facing]");
            }
            int x = 0;
            int y = 0;
            auto parse_int = [](const std::string& text,
                                int& value) -> bool {
                const auto [ptr, error] =
                    std::from_chars(text.data(), text.data() + text.size(),
                                    value);
                return error == std::errc() &&
                       ptr == text.data() + text.size();
            };
            if (!parse_int(*x_word, x) || !parse_int(*y_word, y)) {
                return fail(line_number, "warp coordinates must be integers");
            }
            if (!validate_warp(*map, x, y, line_number)) {
                return false;
            }
            Facing facing = Facing::Down;
            if (!cursor.at_end()) {
                auto facing_word = cursor.word();
                if (!facing_word) {
                    return fail(line_number, "invalid warp facing");
                }
                const auto parsed = parse_facing(*facing_word);
                if (!parsed) {
                    return fail(line_number,
                                "warp facing must be up, down, left or right");
                }
                facing = *parsed;
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after warp");
            }
            instruction.op = Op::Warp;
            instruction.target = *map;
            instruction.number = x;
            instruction.number2 = y;
            instruction.facing = facing;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "music") {
            auto name = cursor.word();
            if (!name) {
                return fail(line_number, "music needs a track name or stop");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after music");
            }
            if (*name != "stop" && !package_.find_music(*name)) {
                return fail(line_number,
                            std::format("unknown music track \"{}\"", *name));
            }
            instruction.op = Op::Music;
            instruction.target = *name;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "battle") {
            auto enemy = cursor.word();
            if (!enemy) {
                return fail(line_number, "battle needs an enemy id");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after battle");
            }
            if (!package_.find_enemy(*enemy) &&
                !package_.find_encounter(*enemy)) {
                return fail(line_number,
                            std::format("unknown enemy or encounter \"{}\"",
                                        *enemy));
            }
            instruction.op = Op::Battle;
            instruction.target = *enemy;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "end_game") {
            instruction.op = Op::EndGame;
            if (!cursor.at_end()) {
                auto message = cursor.quoted();
                if (!message) {
                    return fail(line_number, cursor.error());
                }
                if (!parse_template(*message, instruction.text, line_number,
                                    "end_game message")) {
                    return false;
                }
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after end_game");
            }
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "notify") {
            auto message = cursor.quoted();
            if (!message) {
                return fail(line_number, cursor.error());
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after notify");
            }
            instruction.op = Op::Notify;
            if (!parse_template(*message, instruction.text, line_number,
                                "notify text")) {
                return false;
            }
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "exec") {
            if (!package_.manifest().permissions.exec) {
                return fail(line_number,
                            "script uses exec but game.json does not request "
                            "permissions.exec");
            }
            auto command = cursor.quoted();
            if (!command) {
                return fail(line_number, cursor.error());
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after exec");
            }
            instruction.op = Op::Exec;
            if (!parse_template(*command, instruction.command, line_number,
                                "exec command")) {
                return false;
            }
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "read_file") {
            if (package_.manifest().permissions.files ==
                Permissions::Files::None) {
                return fail(line_number,
                            "script uses read_file but game.json does not "
                            "request permissions.files");
            }
            auto path = cursor.quoted();
            if (!path) {
                return fail(line_number, cursor.error());
            }
            if (!cursor.literal("->")) {
                return fail(line_number, "expected '->' after read_file path");
            }
            auto target = cursor.word();
            if (!target) {
                return fail(line_number, "read_file needs a destination variable");
            }
            const bool valid_target =
                (target->starts_with("var.") && is_slug(target->substr(4))) ||
                (target->starts_with("flag.") && is_slug(target->substr(5)));
            if (!valid_target) {
                return fail(line_number,
                            "read_file destination must be var.<name> or "
                            "flag.<name>");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after read_file");
            }
            instruction.op = Op::ReadFile;
            if (!parse_template(*path, instruction.path, line_number,
                                "read_file path")) {
                return false;
            }
            instruction.read_target = *target;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "write_file") {
            if (package_.manifest().permissions.files !=
                Permissions::Files::Write) {
                return fail(line_number,
                            "script uses write_file but game.json does not "
                            "request permissions.files = \"write\"");
            }
            auto path = cursor.quoted();
            auto content = cursor.quoted();
            if (!path || !content) {
                return fail(line_number,
                            cursor.error().empty()
                                ? "write_file needs a path and a text argument"
                                : cursor.error());
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after write_file");
            }
            instruction.op = Op::WriteFile;
            if (!parse_template(*path, instruction.path, line_number,
                                "write_file path") ||
                !parse_template(*content, instruction.content, line_number,
                                "write_file text")) {
                return false;
            }
            emit(std::move(instruction));
            return true;
        }

        if (cmd == "achievement") {
            auto id = cursor.word();
            if (!id) {
                return fail(line_number, "achievement needs an id");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after achievement");
            }
            if (!package_.find_achievement(*id)) {
                return fail(line_number,
                            std::format("unknown achievement \"{}\"", *id));
            }
            instruction.op = Op::Achievement;
            instruction.target = *id;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "set_class") {
            auto id = cursor.word();
            if (!id) {
                return fail(line_number, "set_class needs a class id");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after set_class");
            }
            if (!package_.find_class(*id)) {
                return fail(line_number,
                            std::format("unknown class \"{}\"", *id));
            }
            instruction.op = Op::SetClass;
            instruction.target = *id;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "learn_skill") {
            auto id = cursor.word();
            if (!id) {
                return fail(line_number, "learn_skill needs a skill id");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after learn_skill");
            }
            if (!package_.find_skill(*id)) {
                return fail(line_number,
                            std::format("unknown skill \"{}\"", *id));
            }
            instruction.op = Op::LearnSkill;
            instruction.target = *id;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "gain_skill_points") {
            instruction.op = Op::GainSkillPoints;
            if (!parse_expression_into(cursor.rest(), instruction.expression,
                                       line_number)) {
                return false;
            }
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "equip") {
            auto id = cursor.word();
            if (!id) {
                return fail(line_number, "equip needs an item id");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after equip");
            }
            const ItemDef* item = package_.find_item(*id);
            if (!item) {
                return fail(line_number,
                            std::format("unknown item \"{}\"", *id));
            }
            if (!item->is_equipment()) {
                return fail(line_number,
                            std::format("item \"{}\" is not equipment", *id));
            }
            instruction.op = Op::Equip;
            instruction.target = *id;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "unequip") {
            auto slot = cursor.word();
            if (!slot) {
                return fail(line_number,
                            "unequip needs weapon, armor or accessory");
            }
            if (!cursor.at_end()) {
                return fail(line_number, "unexpected text after unequip");
            }
            if (!parse_equip_slot(*slot)) {
                return fail(line_number,
                            "unequip slot must be weapon, armor or accessory");
            }
            instruction.op = Op::Unequip;
            instruction.target = *slot;
            emit(std::move(instruction));
            return true;
        }
        if (cmd == "join" || cmd == "leave") {
            auto id = cursor.word();
            if (!id) {
                return fail(line_number, cmd + " needs an actor id");
            }
            if (!cursor.at_end()) {
                return fail(line_number,
                            "unexpected text after " + cmd);
            }
            if (!package_.find_actor(*id)) {
                return fail(line_number,
                            std::format("unknown actor \"{}\"", *id));
            }
            instruction.op = (cmd == "join") ? Op::Join : Op::Leave;
            instruction.target = *id;
            emit(std::move(instruction));
            return true;
        }

        return fail(line_number,
                    std::format("unknown command \"{}\"", cmd));
    }

    bool resolve_labels() {
        for (const auto& instruction : program_.code) {
            if (instruction.op == Op::Jump) {
                if (!program_.labels.contains(instruction.target)) {
                    return fail(instruction.line,
                                std::format("jump target \"{}\" does not exist",
                                            instruction.target));
                }
            }
            if (instruction.op == Op::Choice) {
                for (const auto& option : instruction.options) {
                    if (!program_.labels.contains(option.target)) {
                        return fail(
                            option.line,
                            std::format("choice target \"{}\" does not exist",
                                        option.target));
                    }
                }
            }
        }
        for (const auto& instruction : program_.code) {
            if (instruction.op == Op::IfFalse || instruction.op == Op::Goto) {
                if (instruction.jump_target < 0 ||
                    static_cast<std::size_t>(instruction.jump_target) >
                        program_.code.size()) {
                    return fail(instruction.line,
                                "internal compiler error: unresolved jump");
                }
            }
        }
        return true;
    }

    const Package& package_;
    std::string path_;
    Program program_;
    std::vector<Block> blocks_;
    std::string error_;
};

} // namespace

std::expected<ProgramPtr, std::string> compile(const Package& package,
                                               std::string_view path,
                                               std::string_view source) {
    Compiler compiler(package, std::string(path));
    return compiler.run(source);
}

std::expected<std::map<std::string, ProgramPtr, std::less<>>, std::string>
compile_all(const Package& package) {
    std::map<std::string, ProgramPtr, std::less<>> programs;
    std::string errors;
    for (const auto& path : package.script_paths()) {
        const std::string* source = package.script_source(path);
        if (!source) {
            errors += std::format("{}: script source missing\n", path);
            continue;
        }
        auto program = compile(package, path, *source);
        if (!program) {
            errors += program.error();
            errors += '\n';
            continue;
        }
        programs.emplace(path, std::move(*program));
    }
    if (!errors.empty()) {
        return std::unexpected(errors);
    }
    return programs;
}

} // namespace gf::game::script
