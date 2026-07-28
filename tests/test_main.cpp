#include "test_support.hpp"

#include <exception>
#include <iostream>

void runInputManagerTests();
void runAssetStoreTests();
void runConnectionControllerTests();
void runDocumentControllerTests();
void runDocumentRegistryTests();
void runProtocolTests();
void runRateLimiterTests();
void runRuntimeTests();
void runSampProfileTests();
void runSessionRegistryTests();
void runTargetControllerTests();
void runTargetUiModelTests();
void runTargetRegistryTests();
void runUiDebuggerTests();
void runUiLocalizationTests();
void runUiScalingTests();
void runUiVisibilityTests();
void runVehicleControllerTests();
void runVehicleRegistryTests();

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
        runDocumentRegistryTests();
        runDocumentControllerTests();
        runTargetRegistryTests();
        runTargetControllerTests();
        runTargetUiModelTests();
        runInputManagerTests();
        runRuntimeTests();
        runUiDebuggerTests();
        runUiLocalizationTests();
        runUiScalingTests();
        runUiVisibilityTests();
        runVehicleRegistryTests();
        runVehicleControllerTests();
        std::cout << "OpenMP+ tests passed.\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
