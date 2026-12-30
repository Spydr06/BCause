#include <sys/wait.h>

#include "fixture.h"

//
// Run command and return its output.
//
static std::string run(const std::string &cmd)
{
    FILE *pipe = popen(cmd.c_str(), "r");
    EXPECT_TRUE(pipe != nullptr);
    if (!pipe)
        return "";

    std::string output = stream_contents(pipe);
    EXPECT_EQ(WEXITSTATUS(pclose(pipe)), 0) << cmd;
    return output;
}

//
// Compile B code with -O1 and run it.
// Return captured output.
//
static std::string compile_and_run_optimized(const std::string &name, const std::string &source_code)
{
    create_file(name + ".b", source_code);
    run("../bcause -O1 -L.. " + name + ".b -o " + name);
    return run("./" + name);
}

//
// Compile B code to assembly with the given optimization option.
// Return the assembly code.
//
static std::string compile_to_assembly(const std::string &name, const std::string &source_code, const char *option)
{
    create_file(name + ".b", source_code);
    run(std::string("../bcause ") + option + " -S " + name + ".b -o " + name + ".s");
    return file_contents(name + ".s");
}

static bool contains(const std::string &str, const char *substr)
{
    return str.find(substr) != std::string::npos;
}

TEST_F(bcause, optimization_immediate_operands)
{
    auto output = compile_and_run_optimized(test_name, R"(
        main() {
            auto a, b;
            a = 100;
            b = 7;
            printf("%d %d %d*n", a + 1, a - 1, 1 - a);
            printf("%d %d %d*n", a * 3, a / 3, a % 3);
            printf("%d %d %d*n", a << 2, a >> 2, a << 63);
            printf("%d %d*n", a << 0, a + 0);
            printf("%d %d %d*n", a & 12, a | 3, a + 2147483647);
            printf("%d %d*n", a + 2147483648, a - 4294967296);
            printf("%d %d %d %d*n", a < 101, a <= 100, a > 100, a >= 100);
            printf("%d %d*n", a == 100, a != 100);
            printf("%d %d*n", a + b * 3 - 2, (a + 1) * 2 + 3);
            printf("%d %d*n", a - 1 - 2, a + 1 * 3);
            printf("%d*n", a < 0 + 1 + 200);
        }
    )");
    const std::string expect = R"(101 99 -99
300 33 1
400 25 0
100 100
4 103 2147483747
2147483748 -4294967196
1 1 0 1
1 0
119 205
97 103
1
)";
    EXPECT_EQ(output, expect);
}

TEST_F(bcause, optimization_push_pop)
{
    const std::string source = R"(
        main() {
            putchar(65);
        }
    )";
    auto unoptimized = compile_to_assembly(test_name, source, "-O0");
    EXPECT_TRUE(contains(unoptimized, "  push %rax\n  pop %rdi\n"));

    auto optimized = compile_to_assembly(test_name, source, "-O1");
    EXPECT_TRUE(contains(optimized, "  mov %rax, %rdi\n"));
    EXPECT_FALSE(contains(optimized, "  pop %rdi\n"));
}

TEST_F(bcause, optimization_direct_call)
{
    const std::string source = R"(
        main() {
            putchar(65);
        }
    )";
    auto unoptimized = compile_to_assembly(test_name, source, "-O0");
    EXPECT_TRUE(contains(unoptimized, "  call *%r10\n"));
    EXPECT_FALSE(contains(unoptimized, "  call putchar\n"));

    auto optimized = compile_to_assembly(test_name, source, "-O1");
    EXPECT_TRUE(contains(optimized, "  call putchar\n"));
    EXPECT_FALSE(contains(optimized, "  call *%r10\n"));
}

TEST_F(bcause, optimization_immediate_assembly)
{
    const std::string source = R"(
        main() {
            auto a;
            a = 41;
            putchar(a + 1);
        }
    )";
    auto unoptimized = compile_to_assembly(test_name, source, "-O0");
    EXPECT_TRUE(contains(unoptimized, "  add %rdi, %rax\n"));

    auto optimized = compile_to_assembly(test_name, source, "-O1");
    EXPECT_TRUE(contains(optimized, "  add $1, %rax\n"));
    EXPECT_FALSE(contains(optimized, "  add %rdi, %rax\n"));
}
