#include "../cloud_util.h"
#include <cassert>
#include <cstdio>

using namespace CloudUtil;

void test_null_body() {
    assert(isNullBody("null"));
    assert(isNullBody("  null\n"));
    assert(isNullBody(""));
    assert(!isNullBody("{\"a\":1}"));
}

void test_get_string() {
    std::string out;
    assert(jsonGetString("{\"idToken\":\"abc.def\",\"x\":1}", "idToken", out));
    assert(out == "abc.def");
    assert(jsonGetString("{\"por\": \"u\\\"1\"}", "por", out));
    assert(out == "u\"1");
    assert(!jsonGetString("{\"n\":5}", "n", out));
    assert(!jsonGetString("{}", "n", out));
}

void test_get_number() {
    long long out = 0;
    assert(jsonGetNumber("{\"pendienteDesde\":1730000000123,\"por\":\"u\"}", "pendienteDesde", out));
    assert(out == 1730000000123LL);
    assert(!jsonGetNumber("{\"a\":\"x\"}", "a", out));
    assert(!jsonGetNumber("{}", "a", out));
}

void test_command_is_fresh() {
    assert(commandIsFresh(1000000, 1005000, 15000));
    assert(!commandIsFresh(1000000, 1020000, 15000));
    assert(commandIsFresh(1030000, 1000000, 15000));
    assert(!commandIsFresh(1100000, 1000000, 15000));
}

void test_json_escape() {
    assert(jsonEscape("Ana \"Q\"") == "Ana \\\"Q\\\"");
    assert(jsonEscape("a\nb") == "ab");
}

int main() {
    test_null_body();
    test_get_string();
    test_get_number();
    test_command_is_fresh();
    test_json_escape();
    printf("cloud_util: 5 pruebas OK\n");
    return 0;
}
