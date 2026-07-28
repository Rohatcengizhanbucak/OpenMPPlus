#if defined _openmp_plus_included
    #endinput
#endif
#define _openmp_plus_included

native OMPPlus_GetProtocolVersion();
native OMPPlus_GetApiVersion();
native bool:OMPPlus_GetVersion(&major, &minor, &patch);
native OMPPlus_GetPlayerCapabilities(playerid);
native bool:OMPPlus_IsReady(playerid);

#define OMPPLUS_API_VERSION (1)
#define OMPPLUS_CAPABILITY_TARGET (1 << 0)
#define OMPPLUS_CAPABILITY_UI (1 << 1)
#define OMPPLUS_CAPABILITY_VEHICLE (1 << 2)
#define OMPPLUS_CAPABILITY_BUILD (1 << 3)
#define OMPPLUS_CAPABILITY_DIAGNOSTICS (1 << 4)

#define OMPPLUS_TARGET_FLAG_HIDE_PROMPT (1 << 0)
#define OMPPLUS_TARGET_FLAG_DIRECT_SELECT (1 << 1)

native bool:OMPPlus_TargetBegin(playerid, targetid, const title[],
    ttl_ms = 1000, flags = 0);
native bool:OMPPlus_TargetAddOption(playerid, targetid, optionid,
    const label[], bool:enabled = true);
native bool:OMPPlus_TargetCommit(playerid, targetid);
native bool:OMPPlus_TargetClear(playerid);

#define OMPPLUS_UI_ACTION_CLOSE_ON_SUCCESS (1 << 0)
#define OMPPLUS_UI_ACTION_ALLOW_PAYLOAD (1 << 1)

native bool:OMPPlus_DocumentBegin(playerid, documentid, const title[],
    ttl_ms = 30000);
native bool:OMPPlus_DocumentAddSlot(playerid, documentid, slotid,
    const label[], const value[], bool:enabled = true);
native bool:OMPPlus_DocumentAddAction(playerid, documentid, actionid,
    slotid, const label[], bool:enabled = true, flags = 0);
native bool:OMPPlus_DocumentCommit(playerid, documentid);
native bool:OMPPlus_DocumentClose(playerid);

#define OMPPLUS_VEHICLE_FLAG_ENGINE (1 << 0)
#define OMPPLUS_VEHICLE_FLAG_LOCKED (1 << 1)
#define OMPPLUS_VEHICLE_FLAG_LIGHTS (1 << 2)

native bool:OMPPlus_VehicleSetState(playerid, vehicleid, health_percent,
    fuel_percent, speed_kph, flags = 0, ttl_ms = 1500);
native bool:OMPPlus_VehicleClear(playerid);

forward OnPlayerOpenMPPlusReady(playerid);
forward OnPlayerOpenMPPlusTargetMode(playerid, targetid, bool:opened);
forward OnPlayerOpenMPPlusTargetSelect(playerid, targetid, optionid);
forward OnPlayerOpenMPPlusDocumentAction(playerid, documentid, actionid,
    slotid, const payload[]);
