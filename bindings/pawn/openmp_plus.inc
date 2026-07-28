#if defined _openmp_plus_included
    #endinput
#endif
#define _openmp_plus_included

native OMPPlus_GetProtocolVersion();
native bool:OMPPlus_IsReady(playerid);

forward OnPlayerOpenMPPlusReady(playerid);
