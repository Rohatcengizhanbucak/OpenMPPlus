#if defined _openmp_plus_included
    #endinput
#endif
#define _openmp_plus_included

native OMPPlus_GetProtocolVersion();
native bool:OMPPlus_IsReady(playerid);

#define OMPPLUS_TARGET_FLAG_HIDE_PROMPT (1 << 0)
#define OMPPLUS_TARGET_FLAG_DIRECT_SELECT (1 << 1)

native bool:OMPPlus_TargetBegin(playerid, targetid, const title[],
    ttl_ms = 1000, flags = 0);
native bool:OMPPlus_TargetAddOption(playerid, targetid, optionid,
    const label[], bool:enabled = true);
native bool:OMPPlus_TargetCommit(playerid, targetid);
native bool:OMPPlus_TargetClear(playerid);

forward OnPlayerOpenMPPlusReady(playerid);
forward OnPlayerOpenMPPlusTargetMode(playerid, targetid, bool:opened);
forward OnPlayerOpenMPPlusTargetSelect(playerid, targetid, optionid);
