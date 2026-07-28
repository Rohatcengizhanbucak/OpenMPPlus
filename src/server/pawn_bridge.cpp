#include "component.hpp"

#include "openmp_plus/api.hpp"

#include <algorithm>

namespace omp_plus::server
{
namespace
{
cell AMX_NATIVE_CALL GetProtocolVersion(AMX*, const cell*)
{
    return protocol::kProtocolVersion;
}

cell AMX_NATIVE_CALL GetApiVersion(AMX*, const cell*)
{
    return kPawnApiVersion;
}

cell AMX_NATIVE_CALL GetVersion(AMX* amx, const cell* params)
{
    const OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    return component &&
                   component->writePawnVersion(amx, params[1], params[2], params[3])
               ? 1
               : 0;
}

cell AMX_NATIVE_CALL GetPlayerCapabilities(AMX*, const cell* params)
{
    const OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    return component
               ? static_cast<cell>(component->playerCapabilities(
                     static_cast<int>(params[1])))
               : 0;
}

cell AMX_NATIVE_CALL IsReady(AMX*, const cell* params)
{
    const OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    return component != nullptr && component->isReady(static_cast<int>(params[1])) ? 1 : 0;
}

cell AMX_NATIVE_CALL TargetBegin(AMX* amx, const cell* params)
{
    OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    if (!component || params[2] <= 0)
        return 0;

    const int lifetime = std::clamp(static_cast<int>(params[4]), 0,
                                    static_cast<int>(protocol::kMaximumTargetLifetimeMilliseconds));
    constexpr std::uint16_t allowedFlags =
        static_cast<std::uint16_t>(protocol::TargetFlag::HidePrompt) |
        static_cast<std::uint16_t>(protocol::TargetFlag::DirectSelect);
    const std::uint16_t flags = static_cast<std::uint16_t>(params[5]) & allowedFlags;
    return component->beginTarget(
               static_cast<int>(params[1]), static_cast<std::uint32_t>(params[2]),
               component->pawnString(amx, params[3], protocol::kMaximumTargetTitleBytes),
               static_cast<std::uint16_t>(lifetime), flags)
               ? 1
               : 0;
}

cell AMX_NATIVE_CALL TargetAddOption(AMX* amx, const cell* params)
{
    OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    if (!component || params[2] <= 0 || params[3] <= 0)
        return 0;

    return component->addTargetOption(
               static_cast<int>(params[1]), static_cast<std::uint32_t>(params[2]),
               {.id = static_cast<std::uint32_t>(params[3]),
                .enabled = params[5] != 0,
                .label = component->pawnString(amx, params[4], protocol::kMaximumTargetLabelBytes)})
               ? 1
               : 0;
}

cell AMX_NATIVE_CALL TargetCommit(AMX*, const cell* params)
{
    OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    return component && params[2] > 0 &&
                   component->publishTarget(static_cast<int>(params[1]),
                                            static_cast<std::uint32_t>(params[2]))
               ? 1
               : 0;
}

cell AMX_NATIVE_CALL TargetClear(AMX*, const cell* params)
{
    OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    return component && component->clearTarget(static_cast<int>(params[1])) ? 1 : 0;
}

cell AMX_NATIVE_CALL DocumentBegin(AMX* amx, const cell* params)
{
    OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    if (!component || params[2] <= 0)
        return 0;

    const int lifetime =
        std::clamp(static_cast<int>(params[4]), 0,
                   static_cast<int>(protocol::kMaximumUiDocumentLifetimeMilliseconds));
    return component->beginDocument(
               static_cast<int>(params[1]), static_cast<std::uint32_t>(params[2]),
               component->pawnString(amx, params[3], protocol::kMaximumUiDocumentTitleBytes),
               static_cast<std::uint32_t>(lifetime))
               ? 1
               : 0;
}

cell AMX_NATIVE_CALL DocumentAddSlot(AMX* amx, const cell* params)
{
    OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    if (!component || params[2] <= 0 || params[3] <= 0)
        return 0;

    return component->addDocumentSlot(
               static_cast<int>(params[1]), static_cast<std::uint32_t>(params[2]),
               {.id = static_cast<std::uint32_t>(params[3]),
                .enabled = params[6] != 0,
                .label =
                    component->pawnString(amx, params[4], protocol::kMaximumUiSlotLabelBytes),
                .value =
                    component->pawnString(amx, params[5], protocol::kMaximumUiSlotValueBytes)})
               ? 1
               : 0;
}

cell AMX_NATIVE_CALL DocumentAddAction(AMX* amx, const cell* params)
{
    OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    if (!component || params[2] <= 0 || params[3] <= 0 || params[4] < 0)
        return 0;

    constexpr std::uint16_t allowedFlags =
        static_cast<std::uint16_t>(protocol::UiActionFlag::CloseOnSuccess) |
        static_cast<std::uint16_t>(protocol::UiActionFlag::AllowPayload);
    const std::uint16_t flags = static_cast<std::uint16_t>(params[7]) & allowedFlags;
    return component->addDocumentAction(
               static_cast<int>(params[1]), static_cast<std::uint32_t>(params[2]),
               {.id = static_cast<std::uint32_t>(params[3]),
                .slotId = static_cast<std::uint32_t>(params[4]),
                .flags = flags,
                .enabled = params[6] != 0,
                .label =
                    component->pawnString(amx, params[5], protocol::kMaximumUiActionLabelBytes)})
               ? 1
               : 0;
}

cell AMX_NATIVE_CALL DocumentCommit(AMX*, const cell* params)
{
    OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    return component && params[2] > 0 &&
                   component->publishDocument(static_cast<int>(params[1]),
                                              static_cast<std::uint32_t>(params[2]))
               ? 1
               : 0;
}

cell AMX_NATIVE_CALL DocumentClose(AMX*, const cell* params)
{
    OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    return component && component->closeDocument(static_cast<int>(params[1])) ? 1 : 0;
}

cell AMX_NATIVE_CALL VehicleSetState(AMX*, const cell* params)
{
    OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    if (!component || params[2] <= 0 || params[3] < 0 || params[3] > 100 ||
        params[4] < 0 || params[4] > 100 || params[5] < 0 ||
        params[5] > protocol::kMaximumVehicleSpeedKph || params[7] < 0)
    {
        return 0;
    }

    constexpr std::uint16_t allowedFlags =
        static_cast<std::uint16_t>(protocol::VehicleFlag::Engine) |
        static_cast<std::uint16_t>(protocol::VehicleFlag::Locked) |
        static_cast<std::uint16_t>(protocol::VehicleFlag::Lights);
    if ((static_cast<std::uint16_t>(params[6]) & ~allowedFlags) != 0)
        return 0;

    const int lifetime = std::clamp(
        static_cast<int>(params[7]), 0,
        static_cast<int>(protocol::kMaximumVehicleStateLifetimeMilliseconds));
    return component->setVehicleState(
               static_cast<int>(params[1]),
               {.vehicleId = static_cast<std::uint32_t>(params[2]),
                .lifetimeMilliseconds = static_cast<std::uint16_t>(lifetime),
                .speedKph = static_cast<std::uint16_t>(params[5]),
                .healthPercent = static_cast<std::uint8_t>(params[3]),
                .fuelPercent = static_cast<std::uint8_t>(params[4]),
                .flags = static_cast<std::uint16_t>(params[6])})
               ? 1
               : 0;
}

cell AMX_NATIVE_CALL VehicleClear(AMX*, const cell* params)
{
    OpenMPPlusComponent* component = OpenMPPlusComponent::instance();
    return component && component->clearVehicleState(static_cast<int>(params[1])) ? 1 : 0;
}
} // namespace

AMX_NATIVE_INFO OpenMPPlusNatives[] = {{"OMPPlus_GetProtocolVersion", GetProtocolVersion},
                                       {"OMPPlus_GetApiVersion", GetApiVersion},
                                       {"OMPPlus_GetVersion", GetVersion},
                                       {"OMPPlus_GetPlayerCapabilities",
                                        GetPlayerCapabilities},
                                       {"OMPPlus_IsReady", IsReady},
                                       {"OMPPlus_TargetBegin", TargetBegin},
                                       {"OMPPlus_TargetAddOption", TargetAddOption},
                                       {"OMPPlus_TargetCommit", TargetCommit},
                                       {"OMPPlus_TargetClear", TargetClear},
                                       {"OMPPlus_DocumentBegin", DocumentBegin},
                                       {"OMPPlus_DocumentAddSlot", DocumentAddSlot},
                                       {"OMPPlus_DocumentAddAction", DocumentAddAction},
                                       {"OMPPlus_DocumentCommit", DocumentCommit},
                                       {"OMPPlus_DocumentClose", DocumentClose},
                                       {"OMPPlus_VehicleSetState", VehicleSetState},
                                       {"OMPPlus_VehicleClear", VehicleClear},
                                       {nullptr, nullptr}};
} // namespace omp_plus::server
