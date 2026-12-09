#include <iostream>

#include "moveout/cli.hpp"

// Kept tiny on purpose: all logic lives in runCli() so it can be unit tested.
int main(int argc, char** argv) {
    try {
        return moveout::runCli(argc, argv, std::cin, std::cout, std::cerr);
    } catch (...) {  // runCli never throws; this is a last line of defence
        std::cout << "{\"error\":\"Analysis failed.\",\"code\":1}\n";
        return 1;
    }
}
