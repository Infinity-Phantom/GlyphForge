#include "framework.hpp"

#include <algorithm>
#include <exception>
#include <iostream>
#include <string>
#include <utility>
#include <vector>

namespace gftest {
namespace {

struct TestEntry {
    std::string name;
    void (*fn)();
};

std::vector<TestEntry>& tests() {
    static std::vector<TestEntry> entries;
    return entries;
}

} // namespace

void register_test(std::string name, void (*fn)()) {
    tests().push_back(TestEntry{std::move(name), fn});
}

void fail(const char* file, int line, const std::string& message) {
    std::ostringstream out;
    out << file << ":" << line << ": " << message;
    throw Failure(out.str());
}

int run_all(int argc, char** argv) {
    std::vector<std::string> filters;
    bool list_only = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--list") {
            list_only = true;
        } else if (arg.rfind("--filter=", 0) == 0) {
            filters.push_back(arg.substr(9));
        } else {
            filters.push_back(arg);
        }
    }

    int run = 0;
    int failed = 0;
    for (const auto& test : tests()) {
        bool selected = filters.empty();
        for (const auto& filter : filters) {
            if (test.name.find(filter) != std::string::npos) {
                selected = true;
                break;
            }
        }
        if (!selected) {
            continue;
        }
        if (list_only) {
            std::cout << test.name << "\n";
            continue;
        }
        ++run;
        try {
            test.fn();
            std::cout << "[ ok ] " << test.name << "\n";
        } catch (const std::exception& error) {
            ++failed;
            std::cout << "[FAIL] " << test.name << "\n       " << error.what()
                      << "\n";
        } catch (...) {
            ++failed;
            std::cout << "[FAIL] " << test.name << "\n       unknown exception\n";
        }
    }
    if (list_only) {
        return 0;
    }
    std::cout << "\n" << (run - failed) << "/" << run << " tests passed\n";
    return failed == 0 ? 0 : 1;
}

} // namespace gftest
