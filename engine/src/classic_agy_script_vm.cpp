#include "captain/classic_agy_script_vm.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <utility>

namespace captain::agy {
namespace {
using I = std::int64_t;
using U = std::uint64_t;
using T = ScriptType;
using O = ScriptOp;
using E = ScriptErrorCode;
constexpr I low_i = (std::numeric_limits<I>::min)();
constexpr I high_i = (std::numeric_limits<I>::max)();
constexpr std::size_t max_stack = 128;
constexpr std::size_t max_json = 1024 * 1024;
constexpr std::size_t max_pack_source = 256 * 1024;

struct Fault { ScriptError error; };
[[noreturn]] void fail(E code, std::size_t offset, std::string message) {
    throw Fault{{code, offset, std::move(message)}};
}
bool valid_type(T type) noexcept { return type == T::integer || type == T::basis_points || type == T::boolean; }
bool letter(char c) noexcept { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
bool digit(char c) noexcept { return c >= '0' && c <= '9'; }
bool space(char c) noexcept { return c == ' ' || c == '\n' || c == '\r' || c == '\t'; }
bool identifier(std::string_view s) noexcept {
    if (s.empty() || s.size() > 64 || !letter(s.front())) { return false; }
    for (const char c : s) { if (!letter(c) && !digit(c)) { return false; } }
    return true;
}
bool reserved(std::string_view name) noexcept {
    return name == "if" || name == "else" || name == "while" || name == "true" ||
           name == "false" || name == "min" || name == "max" || name == "clamp" || name == "scale";
}
bool valid_utf8(std::string_view text) noexcept {
    std::size_t n = 0;
    while (n < text.size()) {
        const auto first = static_cast<unsigned char>(text[n++]);
        if (first < 0x80u) { continue; }
        unsigned count = 0;
        std::uint32_t cp = 0, minimum = 0;
        if (first >= 0xc2u && first <= 0xdfu) { count = 1; cp = first & 0x1fu; minimum = 0x80u; }
        else if (first >= 0xe0u && first <= 0xefu) { count = 2; cp = first & 0x0fu; minimum = 0x800u; }
        else if (first >= 0xf0u && first <= 0xf4u) { count = 3; cp = first & 7u; minimum = 0x10000u; }
        else { return false; }
        if (text.size() - n < count) { return false; }
        for (unsigned j = 0; j < count; ++j) {
            const auto byte = static_cast<unsigned char>(text[n++]);
            if ((byte & 0xc0u) != 0x80u) { return false; }
            cp = (cp << 6) | (byte & 0x3fu);
        }
        if (cp < minimum || cp > 0x10ffffu || (cp >= 0xd800u && cp <= 0xdfffu)) { return false; }
    }
    return true;
}
bool same_variable(const ScriptVariable& a, const ScriptVariable& b) noexcept {
    return a.name == b.name && a.type == b.type && a.minimum == b.minimum &&
           a.maximum == b.maximum && a.initial == b.initial && a.writable == b.writable;
}
void validate_schema(const std::vector<ScriptVariable>& variables) {
    if (variables.size() > script_max_variables) { fail(E::limit, 0, "Too many context variables"); }
    for (std::size_t n = 0; n < variables.size(); ++n) {
        const auto& v = variables[n];
        if (!identifier(v.name) || reserved(v.name) || !valid_type(v.type) ||
            v.minimum > v.maximum || v.initial < v.minimum || v.initial > v.maximum ||
            (v.type == T::boolean && (v.minimum < 0 || v.maximum > 1))) {
            fail(E::schema, n, "Invalid context variable definition");
        }
        for (std::size_t j = 0; j < n; ++j) {
            if (variables[j].name == v.name) { fail(E::schema, n, "Duplicate context variable"); }
        }
    }
}
void validate_context(const std::vector<ScriptVariable>& schema, const ScriptContext& context) {
    if (schema.size() != context.variables.size() || schema.size() != context.values.size()) {
        fail(E::context, 0, "Context shape does not match script schema");
    }
    for (std::size_t n = 0; n < schema.size(); ++n) {
        if (!same_variable(schema[n], context.variables[n])) { fail(E::context, n, "Context schema mismatch"); }
        if (context.values[n] < schema[n].minimum || context.values[n] > schema[n].maximum) {
            fail(E::bounds, n, "Context input is outside declared bounds");
        }
    }
}
U magnitude(I value) noexcept {
    const U raw = static_cast<U>(value);
    return value < 0 ? U{0} - raw : raw;
}
I signed_magnitude(U value, bool negative, std::size_t at) {
    const U limit = static_cast<U>(high_i) + (negative ? 1u : 0u);
    if (value > limit) { fail(E::overflow, at, "Signed 64-bit overflow"); }
    if (!negative) { return static_cast<I>(value); }
    return value == (U{1} << 63) ? low_i : -static_cast<I>(value);
}
// Portable exact 64x64 -> 128 multiply, followed by 128/64 division. All
// intermediates are unsigned; no platform intrinsics or floating point.
I multiply_divide(I a, I b, I divisor, std::size_t at) {
    if (divisor == 0) { fail(E::division_by_zero, at, "Division by zero"); }
    const U x = magnitude(a), y = magnitude(b), d = magnitude(divisor);
    constexpr U mask = 0xffffffffULL;
    const U x0 = x & mask, x1 = x >> 32, y0 = y & mask, y1 = y >> 32;
    const U w0 = x0 * y0;
    const U t = x1 * y0 + (w0 >> 32);
    const U w1 = (t & mask) + x0 * y1;
    const U hi = x1 * y1 + (t >> 32) + (w1 >> 32);
    const U lo = (w1 << 32) | (w0 & mask);
    U remainder = 0, quotient = 0;
    for (int bit = 127; bit >= 0; --bit) {
        const U incoming = bit >= 64 ? (hi >> (bit - 64)) & 1u : (lo >> bit) & 1u;
        const bool carry = (remainder >> 63) != 0;
        remainder = (remainder << 1) | incoming;
        if (carry || remainder >= d) {
            remainder -= d;
            if (bit >= 64) { fail(E::overflow, at, "Signed 64-bit overflow"); }
            quotient |= U{1} << bit;
        }
    }
    return signed_magnitude(quotient, (a < 0) != ((b < 0) != (divisor < 0)), at);
}
I add(I a, I b, std::size_t at) {
    if ((b > 0 && a > high_i - b) || (b < 0 && a < low_i - b)) { fail(E::overflow, at, "Addition overflow"); }
    return a + b;
}
I subtract(I a, I b, std::size_t at) {
    if ((b > 0 && a < low_i + b) || (b < 0 && a > high_i + b)) { fail(E::overflow, at, "Subtraction overflow"); }
    return a - b;
}
T binary_type(O op, T a, T b, std::size_t at, E error) {
    const bool numeric = a != T::boolean && b != T::boolean;
    switch (op) {
    case O::equal: case O::not_equal:
        if (a == b) { return T::boolean; } break;
    case O::less: case O::less_equal: case O::greater: case O::greater_equal:
        if (a == b && numeric) { return T::boolean; } break;
    case O::add: case O::subtract: case O::minimum: case O::maximum:
        if (a == b && numeric) { return a; } break;
    case O::multiply:
        if (numeric) { return a == T::basis_points || b == T::basis_points ? T::basis_points : T::integer; } break;
    case O::divide:
        if (numeric && (a == b || b == T::integer)) { return a; } break;
    case O::modulo:
        if (a == T::integer && b == T::integer) { return T::integer; } break;
    case O::scale:
        if (a == T::integer && b == T::basis_points) { return T::integer; } break;
    default: break;
    }
    fail(error, at, "Incompatible expression types");
}

struct Token {
    std::string_view text;
    std::size_t at = 0;
};
class Compiler {
public:
    Compiler(std::string_view source, const std::vector<ScriptVariable>& vars) : source_(source) { program_.variables = vars; next(); }
    ScriptProgram compile() {
        while (!token_.text.empty()) { statement(); }
        emit(O::halt);
        return std::move(program_);
    }
private:
    std::string_view source_;
    std::size_t cursor_ = 0;
    std::size_t depth_ = 0;
    Token token_;
    ScriptProgram program_;
    struct Depth {
        std::size_t& value;
        explicit Depth(std::size_t& d, std::size_t at) : value(d) {
            if (++value > 64) { fail(E::limit, at, "Script nesting limit exceeded"); }
        }
        ~Depth() { --value; }
    };
    void next() {
        for (;;) {
            while (cursor_ < source_.size() && space(source_[cursor_])) { ++cursor_; }
            if (source_.substr(cursor_, 2) == "//") {
                while (cursor_ < source_.size() && source_[cursor_] != '\n') { ++cursor_; }
            } else if (source_.substr(cursor_, 2) == "/*") {
                const auto end = source_.find("*/", cursor_ + 2);
                if (end == std::string_view::npos) { fail(E::syntax, cursor_, "Unterminated comment"); }
                cursor_ = end + 2;
            } else { break; }
        }
        const auto start = cursor_;
        if (cursor_ < source_.size()) {
            const char c = source_[cursor_++];
            if (letter(c)) {
                while (cursor_ < source_.size() && (letter(source_[cursor_]) || digit(source_[cursor_]))) { ++cursor_; }
            } else if (digit(c)) {
                while (cursor_ < source_.size() && digit(source_[cursor_])) { ++cursor_; }
                if (cursor_ < source_.size() && source_[cursor_] == '.') {
                    ++cursor_;
                    while (cursor_ < source_.size() && digit(source_[cursor_])) { ++cursor_; }
                }
                if (source_.substr(cursor_, 2) == "bp") { cursor_ += 2; }
            } else if (cursor_ < source_.size()) {
                const auto pair = source_.substr(start, 2);
                if (pair == "==" || pair == "!=" || pair == "<=" || pair == ">=" || pair == "&&" || pair == "||") { ++cursor_; }
            }
        }
        token_ = {source_.substr(start, cursor_ - start), start};
    }
    bool take(std::string_view text) {
        if (token_.text != text) { return false; }
        next(); return true;
    }
    void expect(std::string_view text) {
        if (!take(text)) { fail(E::syntax, token_.at, "Expected '" + std::string(text) + "'"); }
    }
    std::size_t emit(O op, I operand = 0, T type = T::integer) {
        if (program_.code.size() >= script_max_instructions) { fail(E::limit, token_.at, "Bytecode limit exceeded"); }
        program_.code.push_back({op, operand, type});
        return program_.code.size() - 1;
    }
    void patch(std::size_t n) { program_.code[n].operand = static_cast<I>(program_.code.size()); }
    std::size_t variable(std::string_view name, std::size_t at) const {
        for (std::size_t n = 0; n < program_.variables.size(); ++n) {
            if (program_.variables[n].name == name) { return n; }
        }
        fail(E::syntax, at, "Unknown context variable: " + std::string(name));
    }
    void boolean(T type) const { if (type != T::boolean) { fail(E::type, token_.at, "Condition requires boolean"); } }
    void statement() {
        const Depth guard(depth_, token_.at);
        if (take(";")) { return; }
        if (take("{")) {
            while (token_.text != "}") {
                if (token_.text.empty()) { fail(E::syntax, token_.at, "Unterminated block"); }
                statement();
            }
            next(); return;
        }
        if (take("if")) {
            expect("("); boolean(expression()); expect(")");
            const auto branch = emit(O::jump_if_false);
            statement();
            if (take("else")) {
                const auto end = emit(O::jump); patch(branch); statement(); patch(end);
            } else { patch(branch); }
            return;
        }
        if (take("while")) {
            const auto start = program_.code.size();
            expect("("); boolean(expression()); expect(")");
            const auto branch = emit(O::jump_if_false);
            statement(); emit(O::jump, static_cast<I>(start)); patch(branch); return;
        }
        const auto n = variable(token_.text, token_.at);
        if (!program_.variables[n].writable) { fail(E::type, token_.at, "Assignment to read-only context variable"); }
        next(); expect("=");
        if (expression() != program_.variables[n].type) { fail(E::type, token_.at, "Assignment type mismatch"); }
        expect(";"); emit(O::store, static_cast<I>(n));
    }
    static int precedence(std::string_view text) noexcept {
        if (text == "||") { return 1; } if (text == "&&") { return 2; }
        if (text == "==" || text == "!=") { return 3; }
        if (text == "<" || text == "<=" || text == ">" || text == ">=") { return 4; }
        if (text == "+" || text == "-") { return 5; }
        if (text == "*" || text == "/" || text == "%") { return 6; }
        return 0;
    }
    static O operation(std::string_view text) {
        if (text == "+") { return O::add; } if (text == "-") { return O::subtract; }
        if (text == "*") { return O::multiply; } if (text == "/") { return O::divide; }
        if (text == "%") { return O::modulo; } if (text == "==") { return O::equal; }
        if (text == "!=") { return O::not_equal; } if (text == "<") { return O::less; }
        if (text == "<=") { return O::less_equal; } if (text == ">") { return O::greater; }
        return O::greater_equal;
    }
    T expression(int minimum = 1) {
        const Depth guard(depth_, token_.at);
        T left = unary();
        for (;;) {
            const int p = precedence(token_.text);
            if (p < minimum) { return left; }
            const Token op = token_; next();
            if (op.text == "&&" || op.text == "||") {
                boolean(left);
                const auto branch = emit(O::jump_if_false);
                if (op.text == "||") {
                    emit(O::push, 1, T::boolean);
                    const auto end = emit(O::jump); patch(branch);
                    boolean(expression(p + 1)); patch(end);
                } else {
                    boolean(expression(p + 1));
                    const auto end = emit(O::jump); patch(branch);
                    emit(O::push, 0, T::boolean); patch(end);
                }
                left = T::boolean;
            } else {
                const auto right = expression(p + 1);
                const auto code = operation(op.text);
                left = binary_type(code, left, right, op.at, E::type); emit(code);
            }
        }
    }
    T number(bool negative) {
        auto text = token_.text;
        const auto at = token_.at;
        const bool raw = text.size() >= 2 && text.substr(text.size() - 2) == "bp";
        if (raw) { text.remove_suffix(2); }
        const auto dot = text.find('.');
        const bool fixed = dot != std::string_view::npos;
        if (fixed && (raw || text.size() - dot - 1 == 0 || text.size() - dot - 1 > 4)) {
            fail(E::syntax, at, "Fixed literals require one to four decimal digits");
        }
        U value = 0;
        const U limit = static_cast<U>(high_i) + (negative ? 1u : 0u);
        const auto append = [&](unsigned d) {
            if (value > (limit - d) / 10u) { fail(E::overflow, at, "Integer literal overflow"); }
            value = value * 10u + d;
        };
        for (const char c : text) { if (c != '.') { append(static_cast<unsigned>(c - '0')); } }
        if (fixed) { for (std::size_t n = text.size() - dot - 1; n < 4; ++n) { append(0); } }
        const T type = fixed || raw ? T::basis_points : T::integer;
        emit(O::push, signed_magnitude(value, negative, at), type); next(); return type;
    }
    T unary() {
        const Depth guard(depth_, token_.at);
        if (take("-")) {
            if (!token_.text.empty() && digit(token_.text.front())) { return number(true); }
            const T type = unary();
            if (type == T::boolean) { fail(E::type, token_.at, "Numeric operand required"); }
            emit(O::negate); return type;
        }
        if (take("+")) {
            const T type = unary();
            if (type == T::boolean) { fail(E::type, token_.at, "Numeric operand required"); }
            return type;
        }
        if (take("!")) { boolean(unary()); emit(O::logical_not); return T::boolean; }
        if (take("(")) { const T type = expression(); expect(")"); return type; }
        if (token_.text == "true" || token_.text == "false") {
            emit(O::push, token_.text == "true" ? 1 : 0, T::boolean); next(); return T::boolean;
        }
        if (!token_.text.empty() && digit(token_.text.front())) { return number(false); }
        const Token name = token_; next();
        if (name.text == "min" || name.text == "max" || name.text == "clamp" || name.text == "scale") {
            expect("("); const T a = expression(); expect(","); const T b = expression();
            const O op = name.text == "min" ? O::minimum : name.text == "max" ? O::maximum : name.text == "clamp" ? O::clamp : O::scale;
            const T type = binary_type(op == O::clamp ? O::minimum : op, a, b, name.at, E::type);
            if (op == O::clamp) {
                expect(","); const T c = expression();
                if (c != a) { fail(E::type, name.at, "Clamp type mismatch"); }
            }
            expect(")"); emit(op); return type;
        }
        const auto n = variable(name.text, name.at);
        emit(O::load, static_cast<I>(n)); return program_.variables[n].type;
    }
};

void verify(const ScriptProgram& program) {
    validate_schema(program.variables);
    const auto count = program.code.size();
    if (count == 0 || count > script_max_instructions) { fail(E::invalid_bytecode, 0, "Invalid bytecode size"); }
    for (std::size_t n = 0; n < count; ++n) {
        const auto& ins = program.code[n];
        if (static_cast<unsigned>(ins.op) > static_cast<unsigned>(O::halt)) { fail(E::invalid_bytecode, n, "Unknown opcode"); }
        if (ins.op == O::push && (!valid_type(ins.type) || (ins.type == T::boolean && ins.operand != 0 && ins.operand != 1))) {
            fail(E::invalid_bytecode, n, "Invalid literal");
        }
        if (ins.op == O::load || ins.op == O::store) {
            if (ins.operand < 0 || static_cast<U>(ins.operand) >= program.variables.size()) { fail(E::invalid_bytecode, n, "Invalid variable index"); }
            if (ins.op == O::store && !program.variables[static_cast<std::size_t>(ins.operand)].writable) { fail(E::invalid_bytecode, n, "Read-only store"); }
        }
        if ((ins.op == O::jump || ins.op == O::jump_if_false) && (ins.operand < 0 || static_cast<U>(ins.operand) >= count)) {
            fail(E::invalid_bytecode, n, "Invalid jump target");
        }
    }
    std::vector<std::vector<T>> states(count);
    std::vector<bool> visited(count, false);
    std::vector<std::size_t> pending{0}; visited[0] = true;
    const auto merge = [&](std::size_t target, const std::vector<T>& stack, std::size_t at) {
        if (target >= count) { fail(E::invalid_bytecode, at, "Bytecode falls off end"); }
        if (visited[target]) {
            if (states[target] != stack) { fail(E::invalid_bytecode, at, "Inconsistent stack at control-flow merge"); }
        } else { visited[target] = true; states[target] = stack; pending.push_back(target); }
    };
    while (!pending.empty()) {
        const auto pc = pending.back(); pending.pop_back();
        const auto& ins = program.code[pc];
        auto stack = states[pc];
        const auto pop = [&]() {
            if (stack.empty()) { fail(E::invalid_bytecode, pc, "Bytecode stack underflow"); }
            const auto type = stack.back(); stack.pop_back(); return type;
        };
        switch (ins.op) {
        case O::push: stack.push_back(ins.type); break;
        case O::load: stack.push_back(program.variables[static_cast<std::size_t>(ins.operand)].type); break;
        case O::store:
            if (pop() != program.variables[static_cast<std::size_t>(ins.operand)].type) { fail(E::invalid_bytecode, pc, "Store type mismatch"); } break;
        case O::negate: {
            const auto type = pop(); if (type == T::boolean) { fail(E::invalid_bytecode, pc, "Invalid numeric unary operand"); }
            stack.push_back(type); break;
        }
        case O::logical_not:
            if (pop() != T::boolean) { fail(E::invalid_bytecode, pc, "Invalid boolean operand"); }
            stack.push_back(T::boolean); break;
        case O::jump: merge(static_cast<std::size_t>(ins.operand), stack, pc); continue;
        case O::jump_if_false:
            if (pop() != T::boolean) { fail(E::invalid_bytecode, pc, "Invalid branch condition"); }
            merge(static_cast<std::size_t>(ins.operand), stack, pc); break;
        case O::halt:
            if (!stack.empty()) { fail(E::invalid_bytecode, pc, "Nonempty stack at halt"); } continue;
        case O::clamp: {
            const auto c = pop(), b = pop(), a = pop();
            const auto type = binary_type(O::minimum, a, b, pc, E::invalid_bytecode);
            if (c != type) { fail(E::invalid_bytecode, pc, "Invalid clamp types"); }
            stack.push_back(type); break;
        }
        default: {
            const auto b = pop(), a = pop(); stack.push_back(binary_type(ins.op, a, b, pc, E::invalid_bytecode)); break;
        }
        }
        if (stack.size() > max_stack) { fail(E::invalid_bytecode, pc, "Bytecode stack limit exceeded"); }
        merge(pc + 1, stack, pc);
    }
}
struct Value { I value; T type; };
void execute(const ScriptProgram& program, ScriptContext& context, U budget, U& consumed) {
    std::vector<Value> stack; stack.reserve(max_stack);
    const auto pop = [&]() { const auto v = stack.back(); stack.pop_back(); return v; };
    std::size_t pc = 0;
    for (;;) {
        if (consumed >= budget) { fail(E::budget_exceeded, pc, "Instruction budget exceeded"); }
        ++consumed;
        const auto& ins = program.code[pc];
        switch (ins.op) {
        case O::push: stack.push_back({ins.operand, ins.type}); break;
        case O::load: {
            const auto n = static_cast<std::size_t>(ins.operand);
            stack.push_back({context.values[n], program.variables[n].type}); break;
        }
        case O::store: {
            const auto n = static_cast<std::size_t>(ins.operand);
            const auto value = pop().value;
            if (value < program.variables[n].minimum || value > program.variables[n].maximum) { fail(E::bounds, pc, "Assignment outside declared bounds"); }
            context.values[n] = value; break;
        }
        case O::jump: pc = static_cast<std::size_t>(ins.operand); continue;
        case O::jump_if_false:
            if (pop().value == 0) { pc = static_cast<std::size_t>(ins.operand); continue; } break;
        case O::halt: return;
        case O::negate:
            if (stack.back().value == low_i) { fail(E::overflow, pc, "Negation overflow"); }
            stack.back().value = -stack.back().value; break;
        case O::logical_not: stack.back().value = stack.back().value == 0 ? 1 : 0; break;
        case O::clamp: {
            const auto hi = pop(), lo = pop(), value = pop();
            if (lo.value > hi.value) { fail(E::bounds, pc, "Reversed clamp bounds"); }
            stack.push_back({(std::max)(lo.value, (std::min)(hi.value, value.value)), value.type}); break;
        }
        default: {
            const auto b = pop(), a = pop();
            I result = 0;
            const auto type = binary_type(ins.op, a.type, b.type, pc, E::invalid_bytecode);
            switch (ins.op) {
            case O::add: result = add(a.value, b.value, pc); break;
            case O::subtract: result = subtract(a.value, b.value, pc); break;
            case O::multiply: result = multiply_divide(a.value, b.value, a.type == T::basis_points && b.type == T::basis_points ? script_basis_point_unit : 1, pc); break;
            case O::divide: result = multiply_divide(a.value, a.type == T::basis_points && b.type == T::basis_points ? script_basis_point_unit : 1, b.value, pc); break;
            case O::scale: result = multiply_divide(a.value, b.value, script_basis_point_unit, pc); break;
            case O::modulo:
                if (b.value == 0) { fail(E::division_by_zero, pc, "Modulo by zero"); }
                result = a.value == low_i && b.value == -1 ? 0 : a.value % b.value; break;
            case O::equal: result = a.value == b.value ? 1 : 0; break;
            case O::not_equal: result = a.value != b.value ? 1 : 0; break;
            case O::less: result = a.value < b.value ? 1 : 0; break;
            case O::less_equal: result = a.value <= b.value ? 1 : 0; break;
            case O::greater: result = a.value > b.value ? 1 : 0; break;
            case O::greater_equal: result = a.value >= b.value ? 1 : 0; break;
            case O::minimum: result = (std::min)(a.value, b.value); break;
            case O::maximum: result = (std::max)(a.value, b.value); break;
            default: fail(E::invalid_bytecode, pc, "Invalid arithmetic instruction");
            }
            stack.push_back({result, type}); break;
        }
        }
        ++pc;
    }
}

constexpr std::array<std::string_view, 8> hook_names{{
    "on_kickoff", "on_stamina_tick", "on_shot_compare", "on_keeper_duel",
    "on_special_check", "on_halftime", "on_goal", "on_custom_qol"
}};
std::string_view type_name(T type) noexcept {
    switch (type) {
    case T::integer: return "integer";
    case T::basis_points: return "basis_points";
    case T::boolean: return "boolean";
    default: return {};
    }
}
void append_utf8(std::string& out, std::uint32_t cp) {
    if (cp < 0x80u) { out.push_back(static_cast<char>(cp)); }
    else if (cp < 0x800u) {
        out.push_back(static_cast<char>(0xc0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3fu)));
    } else if (cp < 0x10000u) {
        out.push_back(static_cast<char>(0xe0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3fu)));
    } else {
        out.push_back(static_cast<char>(0xf0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3fu)));
    }
}
void quote(std::string& out, std::string_view value) {
    constexpr char hex[] = "0123456789abcdef";
    out += '"';
    for (const unsigned char byte : value) {
        if (byte == '"' || byte == '\\') { out += '\\'; out += static_cast<char>(byte); }
        else if (byte < 0x20u) {
            out += "\\u00"; out += hex[byte >> 4]; out += hex[byte & 15u];
        } else { out += static_cast<char>(byte); }
    }
    out += '"';
}
enum class JsonKind { null_value, number, boolean, string, array, object };
struct Json {
    JsonKind kind = JsonKind::null_value;
    I number = 0;
    bool boolean = false;
    std::string string;
    std::vector<Json> array;
    std::vector<std::pair<std::string, Json>> object;
    std::size_t at = 0;
};
class JsonReader {
public:
    explicit JsonReader(std::string_view text) : text_(text) {}
    Json parse() {
        if (text_.size() > max_json) { fail(E::limit, 0, "JSON size limit exceeded"); }
        if (!valid_utf8(text_)) { fail(E::json, 0, "Invalid UTF-8 in JSON"); }
        auto root = value(0); whitespace();
        if (cursor_ != text_.size()) { fail(E::json, cursor_, "Trailing JSON data"); }
        return root;
    }
private:
    std::string_view text_;
    std::size_t cursor_ = 0;
    std::size_t nodes_ = 0;
    void whitespace() { while (cursor_ < text_.size() && space(text_[cursor_])) { ++cursor_; } }
    bool take(char c) {
        whitespace();
        if (cursor_ < text_.size() && text_[cursor_] == c) { ++cursor_; return true; }
        return false;
    }
    void expect(char c) { if (!take(c)) { fail(E::json, cursor_, "Expected JSON punctuation"); } }
    std::uint32_t hex4() {
        std::uint32_t out = 0;
        for (unsigned n = 0; n < 4; ++n) {
            if (cursor_ >= text_.size()) { fail(E::json, cursor_, "Truncated Unicode escape"); }
            const char c = text_[cursor_++];
            unsigned d = 0;
            if (c >= '0' && c <= '9') { d = static_cast<unsigned>(c - '0'); }
            else if (c >= 'a' && c <= 'f') { d = static_cast<unsigned>(c - 'a') + 10u; }
            else if (c >= 'A' && c <= 'F') { d = static_cast<unsigned>(c - 'A') + 10u; }
            else { fail(E::json, cursor_ - 1, "Invalid Unicode escape"); }
            out = (out << 4) | d;
        }
        return out;
    }
    std::string string() {
        expect('"'); std::string out;
        while (cursor_ < text_.size()) {
            const auto byte = static_cast<unsigned char>(text_[cursor_++]);
            if (byte == '"') { return out; }
            if (byte < 0x20u) { fail(E::json, cursor_ - 1, "Unescaped control byte"); }
            if (byte != '\\') { out += static_cast<char>(byte); continue; }
            if (cursor_ >= text_.size()) { fail(E::json, cursor_, "Truncated string escape"); }
            const char escaped = text_[cursor_++];
            switch (escaped) {
            case '"': case '\\': case '/': out += escaped; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'u': {
                auto cp = hex4();
                if (cp >= 0xd800u && cp <= 0xdbffu) {
                    if (text_.substr(cursor_, 2) != "\\u") { fail(E::json, cursor_, "Missing low surrogate"); }
                    cursor_ += 2;
                    const auto low = hex4();
                    if (low < 0xdc00u || low > 0xdfffu) { fail(E::json, cursor_ - 4, "Invalid low surrogate"); }
                    cp = 0x10000u + ((cp - 0xd800u) << 10) + low - 0xdc00u;
                } else if (cp >= 0xdc00u && cp <= 0xdfffu) { fail(E::json, cursor_ - 4, "Unpaired low surrogate"); }
                append_utf8(out, cp); break;
            }
            default: fail(E::json, cursor_ - 1, "Unknown string escape");
            }
        }
        fail(E::json, cursor_, "Unterminated JSON string");
    }
    Json value(std::size_t depth) {
        if (depth > 32 || ++nodes_ > 16384) { fail(E::limit, cursor_, "JSON complexity limit exceeded"); }
        whitespace();
        if (cursor_ >= text_.size()) { fail(E::json, cursor_, "Expected JSON value"); }
        Json out; out.at = cursor_;
        const char c = text_[cursor_];
        if (c == '"') { out.kind = JsonKind::string; out.string = string(); }
        else if (take('{')) {
            out.kind = JsonKind::object;
            if (take('}')) { return out; }
            do {
                const auto at = cursor_;
                auto key = string(); expect(':');
                for (const auto& item : out.object) {
                    if (item.first == key) { fail(E::json, at, "Duplicate JSON key"); }
                }
                out.object.emplace_back(std::move(key), value(depth + 1));
            } while (take(','));
            expect('}');
        } else if (take('[')) {
            out.kind = JsonKind::array;
            if (take(']')) { return out; }
            do { out.array.push_back(value(depth + 1)); } while (take(','));
            expect(']');
        } else if (c == '-' || digit(c)) {
            out.kind = JsonKind::number;
            const bool negative = c == '-';
            if (negative) { ++cursor_; }
            if (cursor_ >= text_.size() || !digit(text_[cursor_])) { fail(E::json, cursor_, "Expected integer digits"); }
            const auto start = cursor_;
            U raw = 0;
            const U limit = static_cast<U>(high_i) + (negative ? 1u : 0u);
            while (cursor_ < text_.size() && digit(text_[cursor_])) {
                const U d = static_cast<U>(text_[cursor_++] - '0');
                if (raw > (limit - d) / 10u) { fail(E::json, out.at, "JSON integer overflow"); }
                raw = raw * 10u + d;
            }
            if (cursor_ - start > 1 && text_[start] == '0') { fail(E::json, start, "Leading zero in JSON number"); }
            out.number = signed_magnitude(raw, negative, out.at);
        } else if (text_.substr(cursor_, 4) == "true") {
            cursor_ += 4; out.kind = JsonKind::boolean; out.boolean = true;
        } else if (text_.substr(cursor_, 5) == "false") {
            cursor_ += 5; out.kind = JsonKind::boolean;
        } else if (text_.substr(cursor_, 4) == "null") { cursor_ += 4; }
        else { fail(E::json, cursor_, "Invalid JSON value"); }
        return out;
    }
};
void kind(const Json& value, JsonKind expected) {
    if (value.kind != expected) { fail(E::json, value.at, "Incorrect JSON field type"); }
}
void keys(const Json& object, std::initializer_list<std::string_view> allowed) {
    kind(object, JsonKind::object);
    if (object.object.size() != allowed.size()) { fail(E::json, object.at, "Missing or unknown JSON fields"); }
    for (const auto& item : object.object) {
        if (std::find(allowed.begin(), allowed.end(), item.first) == allowed.end()) { fail(E::json, object.at, "Unknown JSON field"); }
    }
}
const Json& field(const Json& object, std::string_view name, JsonKind expected) {
    for (const auto& item : object.object) {
        if (item.first == name) { kind(item.second, expected); return item.second; }
    }
    fail(E::json, object.at, "Missing JSON field");
}
ScriptPack decode(const Json& root) {
    keys(root, {"version", "variables", "scripts"});
    const auto version = field(root, "version", JsonKind::number).number;
    if (version != 1) { fail(E::schema, root.at, "Unsupported script pack version"); }
    ScriptPack pack;
    const auto& variables = field(root, "variables", JsonKind::array);
    const auto& scripts = field(root, "scripts", JsonKind::array);
    if (variables.array.size() > script_max_variables || scripts.array.size() > script_max_scripts) { fail(E::limit, root.at, "Script pack collection limit exceeded"); }
    for (const auto& item : variables.array) {
        keys(item, {"name", "type", "min", "max", "initial", "writable"});
        ScriptVariable variable;
        variable.name = field(item, "name", JsonKind::string).string;
        const auto& type = field(item, "type", JsonKind::string).string;
        if (type == "integer") { variable.type = T::integer; }
        else if (type == "basis_points") { variable.type = T::basis_points; }
        else if (type == "boolean") { variable.type = T::boolean; }
        else { fail(E::schema, item.at, "Unknown variable type"); }
        variable.minimum = field(item, "min", JsonKind::number).number;
        variable.maximum = field(item, "max", JsonKind::number).number;
        variable.initial = field(item, "initial", JsonKind::number).number;
        variable.writable = field(item, "writable", JsonKind::boolean).boolean;
        pack.variables.push_back(std::move(variable));
    }
    for (const auto& item : scripts.array) {
        keys(item, {"id", "hook", "enabled", "source"});
        ScriptEntry entry;
        entry.id = field(item, "id", JsonKind::string).string;
        const auto& hook = field(item, "hook", JsonKind::string);
        if (!parse_script_hook(hook.string, entry.hook)) { fail(E::schema, hook.at, "Unknown gameplay hook"); }
        entry.enabled = field(item, "enabled", JsonKind::boolean).boolean;
        entry.source = field(item, "source", JsonKind::string).string;
        pack.scripts.push_back(std::move(entry));
    }
    return pack;
}
std::string encode(const ScriptPack& pack, bool active_only);
ScriptPack normalized(const ScriptPack& input) {
    if (input.version != 1) { fail(E::schema, 0, "Unsupported script pack version"); }
    if (input.scripts.size() > script_max_scripts) { fail(E::limit, 0, "Too many scripts"); }
    validate_schema(input.variables);
    std::size_t total = 0;
    for (const auto& entry : input.scripts) {
        if (!identifier(entry.id) || script_hook_name(entry.hook).empty()) { fail(E::schema, 0, "Invalid script ID or hook"); }
        if (entry.source.size() > script_max_source_bytes || entry.source.size() > max_pack_source - total) {
            fail(E::limit, 0, "Pack source size limit exceeded");
        }
        total += entry.source.size();
    }
    auto pack = input;
    std::sort(pack.variables.begin(), pack.variables.end(), [](const auto& a, const auto& b) { return a.name < b.name; });
    std::sort(pack.scripts.begin(), pack.scripts.end(), [](const auto& a, const auto& b) { return a.id < b.id; });
    std::string previous;
    for (const auto& entry : pack.scripts) {
        if (entry.id == previous) { fail(E::schema, 0, "Duplicate script ID"); }
        previous = entry.id;
        ScriptProgram program; ScriptError error;
        if (!compile_script(entry.source, pack.variables, program, error)) {
            error.message = "Script '" + entry.id + "': " + error.message;
            throw Fault{std::move(error)};
        }
    }
    // Validate the complete wire representation too, including disabled entries.
    // Short escapes in input JSON can grow during canonical serialization.
    static_cast<void>(encode(pack, false));
    return pack;
}
std::string encode(const ScriptPack& pack, bool active_only) {
    std::string out = "{\"version\":1,\"variables\":[";
    bool first = true;
    for (const auto& v : pack.variables) {
        if (!first) { out += ','; } first = false;
        out += "{\"name\":"; quote(out, v.name);
        out += ",\"type\":"; quote(out, type_name(v.type));
        out += ",\"min\":" + std::to_string(v.minimum) + ",\"max\":" + std::to_string(v.maximum);
        out += ",\"initial\":" + std::to_string(v.initial) + ",\"writable\":";
        out += v.writable ? "true}" : "false}";
    }
    out += "],\"scripts\":["; first = true;
    for (const auto& entry : pack.scripts) {
        if (active_only && !entry.enabled) { continue; }
        if (!first) { out += ','; } first = false;
        out += "{\"id\":"; quote(out, entry.id);
        out += ",\"hook\":"; quote(out, script_hook_name(entry.hook));
        out += ",\"enabled\":"; out += entry.enabled ? "true" : "false";
        out += ",\"source\":"; quote(out, entry.source); out += '}';
    }
    out += "]}";
    if (out.size() > max_json) { fail(E::limit, 0, "Serialized JSON size limit exceeded"); }
    return out;
}
U fingerprint_of(const ScriptPack& normalized_pack) {
    U hash = 14695981039346656037ULL;
    const auto append = [&](std::string_view text) {
        for (const unsigned char byte : text) { hash ^= byte; hash *= 1099511628211ULL; }
    };
    append("captain.agy.script-vm.v1\n"); append(encode(normalized_pack, true));
    return hash;
}
} // namespace

bool make_script_context(const std::vector<ScriptVariable>& variables, ScriptContext& output, ScriptError& error) {
    try {
        validate_schema(variables);
        ScriptContext candidate; candidate.variables = variables;
        for (const auto& v : variables) { candidate.values.push_back(v.initial); }
        output = std::move(candidate); error = {}; return true;
    } catch (const Fault& fault) { error = fault.error; return false; }
}
bool compile_script(std::string_view source, const std::vector<ScriptVariable>& variables, ScriptProgram& output, ScriptError& error) {
    try {
        validate_schema(variables);
        if (source.size() > script_max_source_bytes) { fail(E::limit, 0, "Script source limit exceeded"); }
        if (!valid_utf8(source)) { fail(E::syntax, 0, "Invalid UTF-8 script source"); }
        auto candidate = Compiler(source, variables).compile(); verify(candidate);
        output = std::move(candidate); error = {}; return true;
    } catch (const Fault& fault) { error = fault.error; return false; }
}
bool validate_script_bytecode(const ScriptProgram& program, ScriptError& error) {
    try { verify(program); error = {}; return true; }
    catch (const Fault& fault) { error = fault.error; return false; }
}
ScriptRunResult run_script(const ScriptProgram& program, ScriptContext& context, U budget) {
    ScriptRunResult result;
    try {
        if (budget > script_max_budget) { fail(E::limit, 0, "Instruction budget exceeds sandbox limit"); }
        verify(program); validate_context(program.variables, context);
        auto candidate = context; execute(program, candidate, budget, result.instructions);
        context = std::move(candidate); result.ok = true;
    } catch (const Fault& fault) { result.error = fault.error; }
    return result;
}
std::string_view script_hook_name(ScriptHook hook) noexcept {
    const auto n = static_cast<std::size_t>(hook);
    return n < hook_names.size() ? hook_names[n] : std::string_view{};
}
bool parse_script_hook(std::string_view name, ScriptHook& output) noexcept {
    for (std::size_t n = 0; n < hook_names.size(); ++n) {
        if (hook_names[n] == name) { output = static_cast<ScriptHook>(n); return true; }
    }
    return false;
}
bool script_pack_to_json(const ScriptPack& pack, std::string& output, ScriptError& error) {
    try {
        auto json = encode(normalized(pack), false);
        output = std::move(json); error = {}; return true;
    } catch (const Fault& fault) { error = fault.error; return false; }
}
bool script_pack_from_json(std::string_view json, ScriptPack& output, ScriptError& error) {
    try {
        auto candidate = normalized(decode(JsonReader(json).parse()));
        output = std::move(candidate); error = {}; return true;
    } catch (const Fault& fault) { error = fault.error; return false; }
}
bool active_script_fingerprint(const ScriptPack& pack, U& output, ScriptError& error) {
    try {
        const U hash = fingerprint_of(normalized(pack));
        output = hash; error = {}; return true;
    } catch (const Fault& fault) { error = fault.error; return false; }
}
bool ScriptHookRegistry::load(const ScriptPack& pack, ScriptError& error) {
    try {
        auto candidate = normalized(pack);
        const U hash = fingerprint_of(candidate);
        std::vector<RegisteredScript> scripts;
        for (const auto& entry : candidate.scripts) {
            if (!entry.enabled) { continue; }
            RegisteredScript script; script.hook = entry.hook;
            if (!compile_script(entry.source, candidate.variables, script.program, error)) { throw Fault{error}; }
            scripts.push_back(std::move(script));
        }
        variables_.swap(candidate.variables); scripts_.swap(scripts); fingerprint_ = hash;
        error = {}; return true;
    } catch (const Fault& fault) { error = fault.error; return false; }
}
ScriptRunResult ScriptHookRegistry::run(ScriptHook hook, ScriptContext& context, U budget) const {
    ScriptRunResult result;
    try {
        if (script_hook_name(hook).empty()) { fail(E::context, 0, "Unknown gameplay hook"); }
        if (budget > script_max_budget) { fail(E::limit, 0, "Instruction budget exceeds sandbox limit"); }
        validate_context(variables_, context);
        auto candidate = context;
        for (const auto& script : scripts_) {
            if (script.hook == hook) { execute(script.program, candidate, budget, result.instructions); }
        }
        context = std::move(candidate); result.ok = true;
    } catch (const Fault& fault) { result.error = fault.error; }
    return result;
}
const std::vector<ScriptVariable>& ScriptHookRegistry::variables() const noexcept { return variables_; }
U ScriptHookRegistry::fingerprint() const noexcept { return fingerprint_; }
}
