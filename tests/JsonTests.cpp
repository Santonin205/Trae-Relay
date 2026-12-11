#include "common/Json.h"

#include <iostream>
#include <string>

namespace {

int failures = 0;

void check(bool condition, const char* name) {
    if (condition) return;
    std::cerr << "FAIL: " << name << '\n';
    ++failures;
}

void expectParse(const std::string& text, bool expected, const char* name) {
    Json value;
    std::string error;
    const bool parsed = Json::parse(text, value, &error);
    check(parsed == expected, name);
    if (parsed != expected)
        std::cerr << "  input=" << text << " error=" << error << '\n';
}

} // namespace

int main() {
    Json object;
    std::string error;
    check(Json::parse("{\"n\":-0,\"d\":1.5e-2}", object, &error), "valid JSON numbers");
    check(object.get("n", Json(-1)).asInt(-1) == 0, "negative zero");
    check(object.get("d", Json(0.0)).asDouble() == 0.015, "decimal exponent");

    expectParse("{\"n\":1-2}", false, "reject trailing number token");
    expectParse("{\"n\":1e}", false, "reject incomplete exponent");
    expectParse("{\"n\":1.}", false, "reject incomplete fraction");
    expectParse("{\"n\":+1}", false, "reject leading plus");
    expectParse("{\"n\":.1}", false, "reject missing integer digits");
    expectParse("{\"n\":01}", false, "reject leading zero");
    expectParse("{\"n\":9223372036854775808}", false, "reject integer overflow");
    expectParse("{\"a\":1,\"a\":2}", false, "reject duplicate keys");

    expectParse("\"\\uD83D\\uDE00\"", true, "accept surrogate pair");
    expectParse("\"\\uD83D\"", false, "reject lone high surrogate");
    expectParse("\"\\uDE00\"", false, "reject lone low surrogate");
    expectParse("\"raw\ncontrol\"", false, "reject unescaped control character");
    expectParse("\"line\\nbreak\"", true, "accept escaped control character");

    std::string deep(160, '[');
    deep.append(160, ']');
    expectParse(deep, false, "reject excessive nesting");

    Json encoded = Json::object();
    encoded.set("text", Json("line\n\t\"slash\\"));
    Json decoded;
    check(Json::parse(encoded.dump(), decoded, &error), "round-trip serialized string");
    check(decoded.get("text", Json("")).asString() == "line\n\t\"slash\\", "preserve string controls");

    if (failures == 0) std::cout << "JsonTests: all checks passed\n";
    return failures == 0 ? 0 : 1;
}
