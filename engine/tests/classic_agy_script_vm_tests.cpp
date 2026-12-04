#include "captain/classic_agy_script_vm.hpp"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace captain::agy;
std::size_t checks = 0;
void check(bool condition, const char* message) {
    ++checks;
    if (!condition) { throw std::runtime_error(message); }
}
std::vector<ScriptVariable> schema() {
    return {{"x", ScriptType::integer, -1000, 1000, 0, true},
            {"ratio", ScriptType::basis_points, -100000, 100000, 10000, true},
            {"flag", ScriptType::boolean, 0, 1, 0, true},
            {"input", ScriptType::integer, 0, 1000, 7, false}};
}
ScriptContext context() {
    ScriptContext c;
    ScriptError e;
    check(make_script_context(schema(), c, e), "make context");
    return c;
}
ScriptProgram program(const std::string& source) {
    ScriptProgram p;
    ScriptError e;
    if (!compile_script(source, schema(), p, e)) {
        throw std::runtime_error("compile: " + e.message + " at " + std::to_string(e.offset));
    }
    check(validate_script_bytecode(p, e), "compiled bytecode validates");
    return p;
}
void language_and_control() {
    auto c = context();
    const auto p = program("// precedence\nx = 2 + 3 * 4; while (x < 20) { x = x + 1; } "
                           "if (x == 20 && input == 7) flag = true; else flag = false; "
                           "ratio = 1.2500; x = scale(x, ratio); x = clamp(x, 0, 24);");
    const auto r = run_script(p, c);
    check(r.ok && r.instructions > 0, "execute control flow");
    check(c.values[0] == 24 && c.values[1] == 12500 && c.values[2] == 1, "control results");
    c = context();
    check(run_script(program("if (false) x = 1; else if (true) x = 3; else x = 2;"), c).ok,
          "nested else");
    check(c.values[0] == 3, "else result");
    check(run_script(program("flag = true || (1 / 0 == 0); flag = false && (1 / 0 == 0);"), c).ok,
          "short circuit prevents division by zero");
    check(c.values[2] == 0, "short circuit bool");
    const auto before = c.values;
    auto r2 = run_script(program("x = 9; while (true) {};"), c, 45);
    check(!r2.ok && r2.error.code == ScriptErrorCode::budget_exceeded && r2.instructions == 45,
          "loop exact budget");
    check(c.values == before, "loop failure atomic");
    r2 = run_script(program("x = 10; x = input / (input - 7);"), c);
    check(!r2.ok && r2.error.code == ScriptErrorCode::division_by_zero && c.values == before,
          "division failure atomic");
    r2 = run_script(program("x = 1001;"), c);
    check(!r2.ok && r2.error.code == ScriptErrorCode::bounds && c.values == before, "bounds atomic");
    const auto empty = program(";");
    check(!run_script(empty, c, 0).ok && run_script(empty, c, 1).ok, "halt costs one instruction");
}
void malformed_and_bytecode() {
    const std::vector<std::string> bad = {
        "x = ;", "x = missing;", "input = 3;", "flag = 1;", "x = 1.0;", "if (1) x = 2;",
        "while (flag) {", "x = 1.00001;", "x = 9223372036854775808;", "x = 1e2;",
        "x = 1.2.3;", "x = true + false;", "x = (1;", "x = 1", "/* unclosed",
        "x = 1 & 2;", "return 1;", "ratio = 1 / 1.0;", "x = clamp(1,2);"
    };
    auto sentinel = program("x = 33;");
    ScriptError e;
    for (const auto& source : bad) {
        const auto old = sentinel.code.size();
        check(!compile_script(source, schema(), sentinel, e), "bad source rejected");
        check(e.code != ScriptErrorCode::none && sentinel.code.size() == old, "compile failure atomic");
        auto c = context();
        check(run_script(sentinel, c).ok && c.values[0] == 33, "old program retained");
    }
    auto c = context();
    const auto before = c.values;
    auto p = program("x = 3;");
    p.code[0].op = static_cast<ScriptOp>(255);
    check(!run_script(p, c).ok && c.values == before, "invalid opcode");
    p = program("x = 3;");
    p.code[0] = {ScriptOp::jump, 9999, ScriptType::integer};
    check(!run_script(p, c).ok, "invalid jump");
    p.code[0] = {ScriptOp::store, 0, ScriptType::integer};
    check(!run_script(p, c).ok, "stack underflow");
    p = program("flag = true;");
    p.code[0].operand = 2;
    check(!run_script(p, c).ok, "noncanonical bool literal");
    p = program("x = 3;");
    c.variables[0].maximum = 999;
    check(!run_script(p, c).ok, "schema mismatch");
    c = context(); c.values[0] = 1001;
    check(!run_script(p, c).ok, "invalid input value");
    auto vars = schema(); vars.push_back(vars[0]);
    const auto old_values = c.values;
    check(!make_script_context(vars, c, e) && c.values == old_values, "duplicate schema atomic");
}
void arithmetic_edges() {
    ScriptError e;
    const auto lo = (std::numeric_limits<std::int64_t>::min)();
    const auto hi = (std::numeric_limits<std::int64_t>::max)();
    const std::vector<ScriptVariable> vars = {
        {"x", ScriptType::integer, lo, hi, 0, true},
        {"r", ScriptType::basis_points, lo, hi, 0, true},
        {"flag", ScriptType::boolean, 0, 1, 0, true}
    };
    const auto evaluate = [&](const std::string& text, std::int64_t expected_x, std::int64_t expected_r) {
        ScriptProgram p; ScriptContext c;
        check(compile_script(text, vars, p, e), "edge arithmetic compile");
        check(make_script_context(vars, c, e), "edge arithmetic context");
        const auto result = run_script(p, c);
        check(result.ok, "edge arithmetic runs");
        check(c.values[0] == expected_x && c.values[1] == expected_r, "edge arithmetic exact result");
    };
    evaluate("x = -9223372036854775808; x = x / 1;", lo, 0);
    evaluate("x = 9223372036854775807 * 1;", hi, 0);
    evaluate("r = 9223372036854775807bp * 1.0000; x = scale(9223372036854775807, 1.0000);", hi, hi);
    evaluate("r = -9223372036854775808bp / 1.0000; x = scale(-9223372036854775808, 1.0000);", lo, lo);
    evaluate("r = 9223372036854775807bp / 9223372036854775807bp;", 0, 10000);
    evaluate("r = -1.2345 * 0.5000; x = scale(-7, 0.5000);", -3, -6172);
    evaluate("r = 1250bp * 2; r = r / 2; x = -7 % 3;", -1, 1250);
    evaluate("x = -9223372036854775808 % -1; r = 2 * 1.2345;", 0, 24690);
    evaluate("x = max(min(5,3),2); r = clamp(1.5, 0.5, 1.25);", 3, 12500);
    evaluate("x = +5 - 8 / 3; r = -0.0001 / 2;", 3, 0);
    evaluate("x = -9223372036854775808 - -9223372036854775808;", 0, 0);
    evaluate("x = scale(9223372036854775807, 9999bp);", 9222449699651090329LL, 0);
    evaluate("x = scale(-9223372036854775808, 9999bp);", -9222449699651090330LL, 0);
    evaluate("x = scale(-9223372036854775808, -9999bp);", 9222449699651090330LL, 0);
    evaluate("x = scale(9223372036854775807, 1bp);", 922337203685477LL, 0);
    evaluate("x = scale(4294967297, 4294967297bp);", 1844674408229948LL, 0);
    evaluate("x = scale(-4294967297, 4294967299bp);", -1844674409088942LL, 0);
    evaluate("r = 9223372036854775807bp / -9223372036854775808bp;", 0, -9999);
    evaluate("r = -9223372036854775808bp / -9223372036854775808bp;", 0, 10000);
    const std::vector<std::string> failures = {
        "x = 9223372036854775807 + 1;", "x = -9223372036854775808 - 1;",
        "x = 9223372036854775807 * 2;", "x = -9223372036854775808 / -1;",
        "x = -(-9223372036854775808);", "r = 9223372036854775807bp / 0.0001;",
        "x = 1 % 0;", "r = 1.0 / 0.0;", "x = clamp(1, 2, 0);"
    };
    for (const auto& text : failures) {
        ScriptContext c; ScriptProgram p;
        check(make_script_context(vars, c, e) && compile_script(text, vars, p, e), "arithmetic failure setup");
        const auto before = c.values;
        check(!run_script(p, c).ok && c.values == before, "arithmetic error atomic");
    }
    // Thousands of deterministic cross-checks against safe native integer math.
    ScriptProgram p; ScriptContext c;
    check(compile_script("x = scale(x, r);", vars, p, e) && make_script_context(vars, c, e), "scale matrix setup");
    for (std::int64_t a = -25000; a <= 25000; a += 1250) {
        for (std::int64_t b = -15000; b <= 15000; b += 750) {
            c.values = {a, b, 0};
            check(run_script(p, c).ok && c.values[0] == (a * b) / 10000, "exact signed scale matrix");
        }
    }
}
std::int64_t value(const ScriptContext& c, const std::string& name) {
    for (std::size_t n = 0; n < c.variables.size(); ++n) {
        if (c.variables[n].name == name) { return c.values[n]; }
    }
    throw std::runtime_error("missing context value");
}
ScriptPack pack() {
    ScriptPack p; p.variables = schema();
    for (unsigned n = 0; n < 8; ++n) {
        p.scripts.push_back({"rule" + std::to_string(n), static_cast<ScriptHook>(n), true,
                             "x = x + " + std::to_string(n + 1) + ";"});
    }
    return p;
}
void hooks_and_replay() {
    ScriptError e; ScriptHookRegistry registry;
    auto p = pack();
    check(registry.load(p, e) && e.code == ScriptErrorCode::none, "registry loads all hooks");
    constexpr const char* names[] = {"on_kickoff", "on_stamina_tick", "on_shot_compare", "on_keeper_duel",
        "on_special_check", "on_halftime", "on_goal", "on_custom_qol"};
    ScriptContext a, b;
    check(make_script_context(registry.variables(), a, e), "hook context"); b = a;
    for (unsigned n = 0; n < 8; ++n) {
        ScriptHook parsed = ScriptHook::on_custom_qol;
        check(script_hook_name(static_cast<ScriptHook>(n)) == names[n] && parse_script_hook(names[n], parsed) &&
              parsed == static_cast<ScriptHook>(n), "hook name roundtrip");
        const auto before = value(a, "x");
        check(registry.run(parsed, a).ok && value(a, "x") == before + n + 1, "every hook executes only its script");
    }
    a = b;
    for (unsigned step = 0; step < 160; ++step) {
        const auto hook = static_cast<ScriptHook>(step % 8);
        const auto ra = registry.run(hook, a), rb = registry.run(hook, b);
        check(ra.ok && rb.ok && ra.instructions == rb.instructions && a.values == b.values,
              "deterministic replay step");
    }
    check(value(a, "x") == 720, "replay final state");
    ScriptHook parsed = ScriptHook::on_goal;
    check(!parse_script_hook("unknown", parsed) && parsed == ScriptHook::on_goal, "invalid hook parse atomic");
    check(script_hook_name(static_cast<ScriptHook>(99)).empty(), "invalid hook name");
    const auto before = a.values;
    check(!registry.run(static_cast<ScriptHook>(99), a).ok && a.values == before, "invalid dispatch atomic");
    p.scripts = {{"z", ScriptHook::on_goal, true, "x = x * 2;"},
                 {"a", ScriptHook::on_goal, true, "x = x + 1;"}};
    check(registry.load(p, e) && make_script_context(registry.variables(), a, e), "ordered registry setup");
    const auto r = registry.run(ScriptHook::on_goal, a);
    check(r.ok && value(a, "x") == 2, "canonical ID dispatch order");
    check(make_script_context(registry.variables(), a, e), "budget reset");
    const auto initial = a.values;
    const auto limited = registry.run(ScriptHook::on_goal, a, r.instructions - 1);
    check(!limited.ok && limited.error.code == ScriptErrorCode::budget_exceeded &&
          limited.instructions == r.instructions - 1 && a.values == initial, "one aggregate hook budget");
    const auto old_fingerprint = registry.fingerprint();
    p.scripts.push_back({"bad", ScriptHook::on_goal, true, "x = ;"});
    check(!registry.load(p, e) && registry.fingerprint() == old_fingerprint, "malformed registration atomic");
    check(registry.run(ScriptHook::on_goal, a).ok && value(a, "x") == 2, "old registry retained");
    p.scripts.pop_back(); p.scripts[0].source = "x = 1 / 0;";
    check(registry.load(p, e) && make_script_context(registry.variables(), a, e), "runtime hook failure setup");
    const auto unchanged = a.values;
    check(!registry.run(ScriptHook::on_goal, a).ok && a.values == unchanged, "later hook script rolls back earlier one");
    check(registry.run(ScriptHook::on_kickoff, a, 0).ok, "empty hook no budget cost");
}
void json_and_fingerprints() {
    ScriptError e; auto p = pack();
    p.scripts[0].source += " // العربية 日本語 \" \\ \n";
    std::string json;
    check(script_pack_to_json(p, json, e), "serialize pack");
    ScriptPack parsed;
    check(script_pack_from_json(json, parsed, e), "parse pack");
    std::string again;
    check(script_pack_to_json(parsed, again, e) && again == json, "canonical roundtrip");
    std::uint64_t fp = 0, fp2 = 0;
    check(active_script_fingerprint(p, fp, e) && active_script_fingerprint(parsed, fp2, e) && fp == fp2, "fingerprint roundtrip");
    std::reverse(p.variables.begin(), p.variables.end()); std::reverse(p.scripts.begin(), p.scripts.end());
    check(script_pack_to_json(p, again, e) && again == json, "canonical ordering");
    check(active_script_fingerprint(p, fp2, e) && fp2 == fp, "order independent fingerprint");
    p.scripts.push_back({"disabled", ScriptHook::on_goal, false, "x = 20;"});
    check(active_script_fingerprint(p, fp2, e) && fp2 == fp, "disabled scripts excluded from fingerprint");
    p.scripts.back().source = "x = 21;";
    check(active_script_fingerprint(p, fp2, e) && fp2 == fp, "disabled text excluded");
    p.scripts.back().enabled = true;
    check(active_script_fingerprint(p, fp2, e) && fp2 != fp, "enabled set changes fingerprint");
    p.scripts.back().source = "x = ;";
    const auto old_fp = fp2;
    check(!active_script_fingerprint(p, fp2, e) && fp2 == old_fp, "invalid fingerprint output atomic");
    const auto sentinel_json = json;
    check(!script_pack_to_json(p, json, e) && json == sentinel_json, "invalid serialize atomic");
    const std::vector<std::string> invalid = {
        "", "null", "[]", "{}", "{\"version\":1,\"version\":1,\"variables\":[],\"scripts\":[]}",
        "{\"version\":2,\"variables\":[],\"scripts\":[]}",
        "{\"version\":1.0,\"variables\":[],\"scripts\":[]}",
        "{\"version\":1,\"variables\":[],\"scripts\":[],\"extra\":0}",
        "{\"version\":1,\"variables\":[],\"scripts\":[],}",
        "{\"version\":01,\"variables\":[],\"scripts\":[]}",
        "{\"version\":1,\"variables\":[],\"scripts\":[]} trailing",
        "{\"version\":1,\"variables\":[],\"scripts\":[{\"id\":\"a\",\"hook\":\"bad\",\"enabled\":true,\"source\":\"\"}]}",
        "{\"version\":1,\"variables\":[],\"scripts\":[{\"id\":\"a\",\"hook\":\"on_goal\",\"enabled\":false,\"source\":\"x = ;\"}]}",
        "{\"version\":1,\"variables\":[],\"scripts\":[{\"id\":\"a\",\"hook\":\"on_goal\",\"enabled\":true,\"source\":\"\\uD800\"}]}",
        "{\"version\":1,\"variables\":[],\"scripts\":[{\"id\":\"a\",\"hook\":\"on_goal\",\"enabled\":true,\"source\":\"\\uDC00\"}]}",
        "{\"version\":9223372036854775808,\"variables\":[],\"scripts\":[]}",
        "{\"version\":1,\"variables\":[],\"scripts\":[],/*x*/\"x\":0}"
    };
    for (const auto& text : invalid) {
        check(!script_pack_from_json(text, parsed, e), "malformed JSON rejected");
        check(script_pack_to_json(parsed, again, e) && again == sentinel_json, "parse output retained atomically");
    }
    ScriptPack empty;
    check(script_pack_to_json(empty, json, e) && json == "{\"version\":1,\"variables\":[],\"scripts\":[]}", "golden canonical empty pack");
    // Independent byte-by-byte FNV-1a oracle over the documented wire form.
    std::uint64_t oracle = 14695981039346656037ULL;
    const std::string bytes = "captain.agy.script-vm.v1\n" + json;
    for (const unsigned char byte : bytes) { oracle ^= byte; oracle *= 1099511628211ULL; }
    check(active_script_fingerprint(empty, fp, e) && fp == oracle, "FNV-1a known serialization oracle");
    const std::string unicode = "{\"scripts\":[{\"source\":\"// \\uD83D\\uDE00\\u0627\\u65E5\\n\",\"enabled\":true,\"hook\":\"on_goal\",\"id\":\"a\"}],\"variables\":[],\"version\":1}";
    check(script_pack_from_json(unicode, parsed, e) && script_pack_to_json(parsed, json, e), "Unicode surrogate pairs and arbitrary key order");
    check(json.find("😀ا日") != std::string::npos, "Unicode decoded correctly");
    std::string invalid_utf8 = unicode;
    const auto where = invalid_utf8.find("// "); invalid_utf8.insert(where + 3, "\xC0\xAF");
    check(!script_pack_from_json(invalid_utf8, parsed, e), "overlong UTF-8 rejected");
    auto bad_pack = pack(); bad_pack.scripts[0].source = "// \xED\xA0\x80";
    check(!script_pack_to_json(bad_pack, json, e), "invalid UTF-8 source rejected");
    bad_pack = pack(); bad_pack.scripts.push_back(bad_pack.scripts[0]);
    check(!script_pack_to_json(bad_pack, json, e), "duplicate IDs rejected");
    bad_pack = pack(); bad_pack.variables[0].type = static_cast<ScriptType>(99);
    check(!script_pack_to_json(bad_pack, json, e), "invalid enum rejected");
}
void sandbox_limits() {
    ScriptError e; auto p = program("x = 1;");
    check(!compile_script(std::string(script_max_source_bytes + 1, ' '), schema(), p, e), "source size cap");
    std::string nesting = "x = "; nesting += std::string(100, '('); nesting += "1"; nesting += std::string(100, ')'); nesting += ";";
    check(!compile_script(nesting, schema(), p, e) && e.code == ScriptErrorCode::limit, "expression depth cap");
    nesting = std::string(100, '{') + std::string(100, '}');
    check(!compile_script(nesting, schema(), p, e), "statement depth cap");
    std::string many;
    for (unsigned n = 0; n < 2200; ++n) { many += "x=1;"; }
    check(!compile_script(many, schema(), p, e), "compile bytecode cap");
    p.code.assign(script_max_instructions + 1, {});
    check(!validate_script_bytecode(p, e), "external bytecode cap");
    p = program("x = 1;");
    auto c = context();
    check(!run_script(p, c, script_max_budget + 1).ok, "hard budget cap");
    ScriptPack parsed;
    check(!script_pack_from_json(std::string(1024 * 1024 + 1, ' '), parsed, e), "JSON size cap");
    auto oversized = pack(); oversized.scripts.resize(script_max_scripts + 1);
    std::string out;
    check(!script_pack_to_json(oversized, out, e), "script count cap");
    auto vars = schema(); vars[0].name = "while";
    check(!make_script_context(vars, c, e), "reserved schema identifier");
    vars = schema(); vars[2].maximum = 2;
    check(!make_script_context(vars, c, e), "boolean schema bounds");
    vars = schema(); vars[0].initial = 1001;
    check(!make_script_context(vars, c, e), "initial context bounds");
}
void adversarial_bytecode_and_syntax() {
    ScriptError e;
    const auto rejected = [&](std::vector<ScriptInstruction> code) {
        ScriptProgram p; p.variables = schema(); p.code = std::move(code);
        auto c = context(); const auto before = c.values;
        const auto result = run_script(p, c);
        check(!result.ok && result.error.code == ScriptErrorCode::invalid_bytecode && c.values == before,
              "adversarial bytecode rejected atomically");
    };
    rejected({});
    rejected({{ScriptOp::push, 0, ScriptType::integer}}); // Falls off end.
    rejected({{ScriptOp::load, -1, ScriptType::integer}, {}});
    rejected({{ScriptOp::push, 5, ScriptType::integer}, {ScriptOp::store, 3, ScriptType::integer}, {}});
    rejected({{ScriptOp::push, 0, static_cast<ScriptType>(99)}, {}});
    rejected({{ScriptOp::push, 1, ScriptType::integer}, {ScriptOp::logical_not, 0, ScriptType::integer}, {}});
    rejected({{ScriptOp::push, 1, ScriptType::boolean}, {ScriptOp::negate, 0, ScriptType::integer}, {}});
    rejected({{ScriptOp::push, 1, ScriptType::integer}, {ScriptOp::jump_if_false, 2, ScriptType::integer}, {}});
    rejected({{ScriptOp::push, 1, ScriptType::boolean}, {ScriptOp::jump_if_false, 4, ScriptType::integer},
              {ScriptOp::push, 1, ScriptType::integer}, {ScriptOp::jump, 4, ScriptType::integer}, {}});
    rejected({{ScriptOp::push, 1, ScriptType::integer}, {ScriptOp::jump, 0, ScriptType::integer}});
    std::vector<ScriptInstruction> big_stack(129, {ScriptOp::push, 1, ScriptType::integer});
    big_stack.push_back({}); rejected(std::move(big_stack));
    ScriptProgram loop; loop.variables = schema(); loop.code = {{ScriptOp::jump, 0, ScriptType::integer}};
    auto c = context();
    check(validate_script_bytecode(loop, e), "well-typed back edge valid");
    const auto r = run_script(loop, c, 17);
    check(!r.ok && r.instructions == 17 && r.error.code == ScriptErrorCode::budget_exceeded, "handwritten loop budget");
    check(run_script(program("flag = !(false || false) && 3 >= 3 && 2 <= 3 && 3 != 2 && 2 < 3 && 3 > 2;"), c).ok &&
          c.values[2] == 1, "all comparison and unary operators");
    check(run_script(program("ratio = 0.0; x = 0; while (x < 10) {ratio = ratio + 0.1; x = x + 1;}"), c).ok &&
          c.values[1] == 10000, "decimal accumulation has zero drift");
    ScriptProgram out;
    check(!compile_script("x = rand();", schema(), out, e), "no implicit randomness");
    check(!compile_script("x = read_file();", schema(), out, e), "no filesystem functions");
    check(!compile_script(std::string("x=0;\0x=1;", 9), schema(), out, e), "embedded NUL outside comments rejected");
}
void json_schema_rejections_and_limits() {
    ScriptError e;
    const std::string base = "{\"version\":1,\"variables\":[{\"name\":\"x\",\"type\":\"integer\",\"min\":-9,\"max\":9,\"initial\":0,\"writable\":true}],\"scripts\":[{\"id\":\"a\",\"hook\":\"on_goal\",\"enabled\":true,\"source\":\"x=1;\"}]}";
    ScriptPack sentinel;
    check(script_pack_from_json(base, sentinel, e), "JSON schema sentinel");
    std::string canonical;
    check(script_pack_to_json(sentinel, canonical, e), "JSON schema baseline");
    const auto reject_mutation = [&](const std::string& old, const std::string& replacement) {
        auto text = base; const auto at = text.find(old);
        check(at != std::string::npos, "mutation field exists"); text.replace(at, old.size(), replacement);
        check(!script_pack_from_json(text, sentinel, e), "malformed JSON schema rejected");
        std::string retained;
        check(script_pack_to_json(sentinel, retained, e) && retained == canonical, "schema failure preserves pack");
    };
    reject_mutation("\"integer\"", "\"real\"");
    reject_mutation("\"min\":-9", "\"min\":10");
    reject_mutation("\"initial\":0", "\"initial\":10");
    reject_mutation("\"writable\":true", "\"writable\":false");
    reject_mutation("\"writable\":true", "\"writable\":1");
    reject_mutation("\"initial\":0", "\"initial\":false");
    reject_mutation("\"enabled\":true", "\"enabled\":0");
    reject_mutation("\"source\":\"x=1;\"", "\"source\":null");
    reject_mutation("\"source\":\"x=1;\"", "\"source\":\"x = ;\"");
    reject_mutation("\"id\":\"a\"", "\"id\":\"\"");
    reject_mutation("\"name\":\"x\"", "\"name\":\"if\"");
    reject_mutation("\"name\":\"x\"", "\"name\":\"x\",\"na\\u006de\":\"x\"");
    reject_mutation("\"version\":1", "\"version\":-1");
    reject_mutation("\"min\":-9", "\"min\":-9223372036854775809");
    reject_mutation("\"min\":-9", "\"min\":1e0");
    reject_mutation("\"source\":\"x=1;\"", "\"source\":\"\\q\"");
    reject_mutation("\"source\":\"x=1;\"", "\"source\":\"\\uD800\\u0061\"");
    const std::vector<std::string> bad_utf8 = {
        "\x80", "\xC0\x80", "\xE0\x80\x80", "\xF0\x80\x80\x80", "\xF4\x90\x80\x80",
        "\xED\xBF\xBF", "\xF5\x80\x80\x80", "\xE2\x82", "\xC2"
    };
    for (const auto& bytes : bad_utf8) {
        reject_mutation("x=1;", "//" + bytes);
        ScriptProgram out;
        check(!compile_script("//" + bytes, schema(), out, e), "invalid UTF-8 rejected by direct compiler");
    }
    auto wide = pack();
    wide.variables[0].minimum = (std::numeric_limits<std::int64_t>::min)();
    wide.variables[0].maximum = (std::numeric_limits<std::int64_t>::max)();
    std::string json;
    check(script_pack_to_json(wide, json, e) && script_pack_from_json(json, sentinel, e), "int64 JSON extrema roundtrip");
    auto too_many = schema();
    for (unsigned n = 0; n < 65; ++n) { too_many.push_back({"v" + std::to_string(n), ScriptType::integer, 0, 1, 0, true}); }
    ScriptContext c;
    check(!make_script_context(too_many, c, e), "variable count limit");
    auto huge = pack(); huge.scripts.resize(5);
    for (auto& script : huge.scripts) { script.source = "//" + std::string(script_max_source_bytes - 2, ' '); }
    check(!script_pack_to_json(huge, json, e), "aggregate source limit");
    std::string deep(40, '['); deep += "0"; deep += std::string(40, ']');
    check(!script_pack_from_json(deep, sentinel, e) && e.code == ScriptErrorCode::limit, "JSON depth limit");
    // Short JSON escapes expand under canonical encoding. Accepted packs must
    // still fit the canonical wire limit for a reliable serialize/parse cycle.
    std::string expanded = "{\"version\":1,\"variables\":[],\"scripts\":[";
    for (unsigned n = 0; n < 4; ++n) {
        if (n != 0) { expanded += ','; }
        expanded += "{\"id\":\"s" + std::to_string(n) + "\",\"hook\":\"on_goal\",\"enabled\":true,\"source\":\"//";
        for (unsigned j = 0; j < 65534; ++j) { expanded += "\\t"; }
        expanded += "\"}";
    }
    expanded += "]}";
    check(!script_pack_from_json(expanded, sentinel, e) && e.code == ScriptErrorCode::limit, "canonical JSON expansion limit");
}
void mutations_and_agreement() {
    ScriptError e; auto p = pack();
    std::uint64_t baseline = 0, changed = 0;
    check(active_script_fingerprint(p, baseline, e), "agreement baseline");
    const auto different = [&](const ScriptPack& candidate) {
        check(active_script_fingerprint(candidate, changed, e) && changed != baseline, "agreement detects rule change");
    };
    p.scripts[0].source += " "; different(p); p = pack();
    p.scripts[0].hook = ScriptHook::on_goal; different(p); p = pack();
    p.scripts[0].id = "renamed"; different(p); p = pack();
    p.scripts[0].enabled = false; different(p); p = pack();
    p.variables[0].maximum = 999; different(p); p = pack();
    p.variables[0].initial = 1; different(p); p = pack();
    p.variables[3].writable = true; different(p); p = pack();
    p.scripts.push_back({"disabled", ScriptHook::on_goal, false, "x=999;"});
    ScriptHookRegistry registry;
    check(registry.load(p, e) && registry.fingerprint() == baseline, "registry agreement token");
    ScriptContext c;
    check(make_script_context(registry.variables(), c, e) && registry.run(ScriptHook::on_goal, c).ok && value(c, "x") == 7,
          "disabled script never executes");
    // Deterministic mutation corpus: successful parses must roundtrip; rejected
    // compiles must preserve the previous program. Runtime failures roll back.
    const std::string source = "x = 1; while (x < 5) { x = x + 1; } if (x == 5) flag = true;";
    const std::string alphabet = "012;{}()=+-*/!&| abc\n";
    auto retained = program("x = 42;");
    for (std::size_t n = 0; n < 256; ++n) {
        auto mutated = source;
        mutated[n % mutated.size()] = alphabet[(n * 7) % alphabet.size()];
        if (compile_script(mutated, schema(), retained, e)) {
            check(validate_script_bytecode(retained, e), "mutated successful compile verifies");
            c = context(); const auto before = c.values;
            const auto result = run_script(retained, c, 400);
            check(result.ok || c.values == before, "mutated runtime atomic");
        } else {
            check(e.code != ScriptErrorCode::none, "mutated compile diagnosed");
            check(validate_script_bytecode(retained, e), "mutated compile preserves old program");
        }
    }
    std::string json;
    check(script_pack_to_json(pack(), json, e), "JSON mutation seed");
    ScriptPack retained_pack = pack();
    const std::string json_chars = "{}[],:\"012-truefalse ";
    for (std::size_t n = 0; n < 256; ++n) {
        auto mutated = json;
        mutated[(n * 17) % mutated.size()] = json_chars[(n * 11) % json_chars.size()];
        std::string before;
        check(script_pack_to_json(retained_pack, before, e), "JSON mutation prior state");
        if (script_pack_from_json(mutated, retained_pack, e)) {
            std::string canonical; ScriptPack roundtrip;
            check(script_pack_to_json(retained_pack, canonical, e) && script_pack_from_json(canonical, roundtrip, e),
                  "accepted JSON mutation roundtrips");
            std::string second;
            check(script_pack_to_json(roundtrip, second, e) && second == canonical, "accepted JSON mutation canonical");
        } else {
            std::string after;
            check(e.code != ScriptErrorCode::none && script_pack_to_json(retained_pack, after, e) && after == before,
                  "rejected JSON mutation atomic");
        }
    }
}
} // namespace

int main() {
    try {
        language_and_control();
        malformed_and_bytecode();
        arithmetic_edges();
        hooks_and_replay();
        json_and_fingerprints();
        sandbox_limits();
        adversarial_bytecode_and_syntax();
        json_schema_rejections_and_limits();
        mutations_and_agreement();
        std::cout << "script VM: " << checks << " checks passed\n";
        return EXIT_SUCCESS;
    } catch (const std::exception& error) {
        std::cerr << "script VM failure after " << checks << " checks: " << error.what() << '\n';
        return EXIT_FAILURE;
    }
}
