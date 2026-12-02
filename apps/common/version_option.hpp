#pragma once

#include <cstdio>
#include <string_view>

#include "app/version.hpp"

namespace cvc::apps {

// The --version option of every program (ADR 0019). If it is the only argument, prints "<program> <version>"
// and returns true: the program then exits. Otherwise returns false and prints nothing.
inline bool printVersionIfRequested(std::string_view program, int argc, char** argv) {
    if (argc != 2 || std::string_view(argv[1]) != "--version") {
        return false;
    }
    std::printf("%.*s %.*s\n", static_cast<int>(program.size()), program.data(), static_cast<int>(app::kVersion.size()),
                app::kVersion.data());
    return true;
}

}  // namespace cvc::apps
