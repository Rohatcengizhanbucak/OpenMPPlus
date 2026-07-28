#include "test_support.hpp"

#include <exception>
#include <iostream>

void runInputManagerTests();
void runAssetStoreTests();
void runConnectionControllerTests();
void runProtocolTests();
void runRateLimiterTests();
void runRuntimeTests();
void runSampProfileTests();
void runSessionRegistryTests();
void runTargetControllerTests();
void runTargetRegistryTests();

int main()
{
    try
    {
        runAssetStoreTests();
        runProtocolTests();
        runSessionRegistryTests();
        runRateLimiterTests();
        runSampProfileTests();
        runConnectionControllerTests();
        runTargetRegistryTests();
        runTargetControllerTests();
        runInputManagerTests();
        runRuntimeTests();
        std::cout << "OpenMP+ tests passed.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
