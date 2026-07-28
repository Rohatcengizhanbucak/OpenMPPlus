#include "component.hpp"

namespace omp_plus::server
{
namespace
{
cell AMX_NATIVE_CALL GetProtocolVersion(AMX*, const cell*)
{
    return protocol::kProtocolVersion;
}

cell AMX_NATIVE_CALL IsReady(AMX*, const cell* params)
{
    const OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    return component != nullptr && component->isReady(static_cast<int>(params[1])) ? 1 : 0;
}
} // namespace

AMX_NATIVE_INFO OpenMPPlusNatives[] = {{"OMPPlus_GetProtocolVersion", GetProtocolVersion},
                                       {"OMPPlus_IsReady", IsReady},
                                       {nullptr, nullptr}};
} // namespace omp_plus::server
