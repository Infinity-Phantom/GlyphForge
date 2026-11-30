#include "framework.hpp"

#include "core/lang.hpp"

#include <filesystem>

int main(int argc, char** argv) {
    // Tests run with the repository root as the working directory; load the
    // real English language file so localized UI strings resolve.
    gf::Lang::instance().discover(std::filesystem::current_path() /
                                  "glyphforge_tests.exe");
    return gftest::run_all(argc, argv);
}
