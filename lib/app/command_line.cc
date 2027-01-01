#include "app/command_line.h"

#include "wm/options.h"

#include <cstdlib>

namespace tiny::app {

std::optional<int> no_arguments(const std::vector<std::string>& args,
                                const char* program, const char* description,
                                std::FILE* out, std::FILE* err)
{
    if (args.empty()) {
        return std::nullopt;
    }
    const bool help = args.front() == "--help";
    fprintf(help ? out : err,
            "usage: %s\n%sDocumentation: " TINY_DOC_URL "applications.html\n",
            program, description);
    return help ? EXIT_SUCCESS : 2;
}

std::vector<std::string> arguments_of(int argc, char** argv)
{
    return argc > 1 ? std::vector<std::string>(argv + 1, argv + argc)
                    : std::vector<std::string>{};
}

wm::Config load_user_config(const char* program, std::FILE* err,
                            std::vector<std::string>* files)
{
    const std::vector<std::string> found = wm::config_files(
            std::getenv("XDG_CONFIG_HOME"), std::getenv("XDG_CONFIG_DIRS"),
            std::getenv("HOME"));
    std::vector<std::string> problems;
    wm::Config config = wm::load_config(found, &problems);
    for (const std::string& problem : problems) {
        fprintf(err, "%s: %s\n", program, problem.c_str());
    }
    if (files != nullptr) {
        *files = found;
    }
    return config;
}

} // namespace tiny::app
