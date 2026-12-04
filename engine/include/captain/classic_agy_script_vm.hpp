#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace captain::agy {

// Optional creator rules, not an emulation of original ROM behavior.
// No I/O, clock, RNG, callbacks, dynamic names or native-code access.
enum class ScriptHook : std::uint8_t {
    on_kickoff, on_stamina_tick, on_shot_compare, on_keeper_duel,
    on_special_check, on_halftime, on_goal, on_custom_qol
};

enum class ScriptType : std::uint8_t { integer, basis_points, boolean };
enum class ScriptErrorCode : std::uint8_t {
    none, syntax, type, schema, limit, invalid_bytecode, context,
    budget_exceeded, division_by_zero, overflow, bounds, json
};

struct ScriptError {
    ScriptErrorCode code = ScriptErrorCode::none;
    std::size_t offset = 0; // Source/JSON byte offset, or bytecode instruction index.
    std::string message;
};

struct ScriptVariable {
    std::string name;
    ScriptType type = ScriptType::integer;
    std::int64_t minimum = 0;
    std::int64_t maximum = 0;
    std::int64_t initial = 0;
    bool writable = true;
};

struct ScriptContext {
    std::vector<ScriptVariable> variables;
    std::vector<std::int64_t> values;
};

// Public bytecode is inspectable. Every execution verifies its operands, CFG,
// stack types, merges and schema before running, including hand-edited code.
enum class ScriptOp : std::uint8_t {
    push, load, store, add, subtract, multiply, divide, modulo, negate,
    logical_not, equal, not_equal, less, less_equal, greater, greater_equal,
    jump, jump_if_false, minimum, maximum, clamp, scale, halt
};
struct ScriptInstruction {
    ScriptOp op = ScriptOp::halt;
    std::int64_t operand = 0;
    ScriptType type = ScriptType::integer; // Used only by push.
};
struct ScriptProgram {
    std::vector<ScriptVariable> variables;
    std::vector<ScriptInstruction> code;
};
struct ScriptRunResult {
    bool ok = false;
    std::uint64_t instructions = 0; // Includes jumps and halt; no free loop steps.
    ScriptError error;
};

constexpr std::int64_t script_basis_point_unit = 10000;
constexpr std::size_t script_max_variables = 64;
constexpr std::size_t script_max_instructions = 4096;
constexpr std::size_t script_max_source_bytes = 65536;
constexpr std::size_t script_max_scripts = 64;
constexpr std::uint64_t script_max_budget = 1000000;

// Grammar: assignments (name = expression;), { blocks }, if (...) statement
// [else statement], while (...) statement, and empty statements. No declarations.
// Expressions: signed int64, true/false, decimal fixed point (<=4 fractional
// digits), raw bp literals (1250bp), variables, parentheses, unary -/+/!,
// *, /, %, +, -, comparisons, ==/!=, &&/|| (short circuit).
// min(a,b), max(a,b), clamp(value,lo,hi) preserve numeric type.
// scale(integer,basis_points) -> integer. Numeric types never implicitly mix,
// except integer * fixed, fixed * integer and fixed / integer -> fixed.
// Fixed * fixed and fixed / fixed -> fixed, truncated toward zero using exact
// wide intermediate arithmetic. Conditions require boolean. Overflow is an error.
// Parsing nesting <=64; VM stack <=128; JSON <=1MiB; aggregate source <=256KiB.
// All bool-returning APIs leave output unchanged on failure and clear error on
// success. Runtime failures leave the entire context unchanged (no clamping).
bool make_script_context(const std::vector<ScriptVariable>& variables,
                         ScriptContext& output, ScriptError& error);
bool compile_script(std::string_view source,
                    const std::vector<ScriptVariable>& variables,
                    ScriptProgram& output, ScriptError& error);
bool validate_script_bytecode(const ScriptProgram& program, ScriptError& error);
ScriptRunResult run_script(const ScriptProgram& program, ScriptContext& context,
                           std::uint64_t budget = 10000);

std::string_view script_hook_name(ScriptHook hook) noexcept;
bool parse_script_hook(std::string_view name, ScriptHook& output) noexcept;

struct ScriptEntry {
    std::string id;
    ScriptHook hook = ScriptHook::on_custom_qol;
    bool enabled = true;
    std::string source;
};
struct ScriptPack {
    std::uint32_t version = 1;
    std::vector<ScriptVariable> variables;
    std::vector<ScriptEntry> scripts;
};

// Strict JSON, exact integer numbers, UTF-8 and JSON surrogate-pair validation.
// Unknown/duplicate/missing keys, duplicate IDs/names, invalid scripts (even
// disabled scripts) and unsupported versions reject the entire pack.
// Canonical output: schema sorted by variable name, scripts sorted by ID,
// compact JSON with fixed key order. Both APIs validate/compile the whole pack.
bool script_pack_to_json(const ScriptPack& pack, std::string& output, ScriptError& error);
bool script_pack_from_json(std::string_view json, ScriptPack& output, ScriptError& error);

// FNV-1a 64 over canonical version/schema/enabled scripts, prefixed by the
// domain "captain.agy.script-vm.v1\n". Disabled entries and container order do
// not affect the result. Source text (including comments/whitespace) does.
// Agreement token only: FNV-1a is not authentication or collision protection.
bool active_script_fingerprint(const ScriptPack& pack, std::uint64_t& output,
                               ScriptError& error);

class ScriptHookRegistry {
public:
    // Atomic replacement, never partial registration. Runs in lexicographic ID
    // order, independently of pack order. No implicit/default gameplay changes.
    bool load(const ScriptPack& pack, ScriptError& error);
    ScriptRunResult run(ScriptHook hook, ScriptContext& context,
                        std::uint64_t budget = 10000) const;
    const std::vector<ScriptVariable>& variables() const noexcept;
    std::uint64_t fingerprint() const noexcept;

private:
    struct RegisteredScript {
        ScriptHook hook = ScriptHook::on_custom_qol;
        ScriptProgram program;
    };
    std::vector<ScriptVariable> variables_;
    std::vector<RegisteredScript> scripts_;
    std::uint64_t fingerprint_ = 0; // Zero before first successful load.
};

} // namespace captain::agy
