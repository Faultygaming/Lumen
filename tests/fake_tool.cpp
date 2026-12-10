// A stand-in for a program the tests start, such as OpenRGB: prints
// FAKE_TOOL_OUTPUT (when set) and exits with FAKE_TOOL_EXIT (default 0),
// ignoring its arguments. A shell script would do on Unix only.

#include <cstdio>
#include <cstdlib>

int main() {
    // std::getenv is fine here: nothing else runs in this process.
#ifdef _MSC_VER
#pragma warning(suppress : 4996)
#endif
    const char *output = std::getenv("FAKE_TOOL_OUTPUT");
#ifdef _MSC_VER
#pragma warning(suppress : 4996)
#endif
    const char *code = std::getenv("FAKE_TOOL_EXIT");
    if (output)
        std::puts(output);
    return code ? std::atoi(code) : 0;
}
