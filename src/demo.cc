// tiny-demo: a test application for window managers and desktop shells.
//
// It exercises what they offer to applications, by hand in its window or by a
// script of commands, and says what it observed (see doc/developers/demo.md). It is built
// on the widgets only and shares no code with tiny-shell, so that a mistake of
// the shell is not repeated in what tests it.

#include <clocale>
#include <iostream>
#include <string>
#include <vector>

#include "demo/program.h"

int main(int argc, char** argv)
{
    // the characters only: the numbers always have a decimal point
    setlocale(LC_CTYPE, "");
    const std::vector<std::string> args(argv + 1, argv + argc);
    return tiny::demo::run_program(args, std::cout, std::cerr);
}
