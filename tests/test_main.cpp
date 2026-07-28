#include "test_support.hpp"

#include <exception>
#include <iostream>

void runInputManagerTests();
void runProtocolTests();
void runRuntimeTests();
void runSessionRegistryTests();

int main()
{
    try
    {
        runProtocolTests();
        runSessionRegistryTests();
        runInputManagerTests();
        runRuntimeTests();
        std::cout << "OpenMP+ foundation tests passed.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
