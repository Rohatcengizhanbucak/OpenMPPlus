#include <open.mp>
#include <openmp_plus>

#define FOUNDATION_TARGET_ID (1001)
#define FOUNDATION_OPTION_TEST (1)

main()
{
    printf("OpenMP+ protocol version: %d", OMPPlus_GetProtocolVersion());
}

public OnFilterScriptInit()
{
    printf("OpenMP+ target demo loaded.");
    return 1;
}

public OnPlayerOpenMPPlusReady(playerid)
{
    printf("OpenMP+ ready for player %d.", playerid);
    OMPPlus_TargetBegin(playerid, FOUNDATION_TARGET_ID, "OpenMP+ Target",
        5000, OMPPLUS_TARGET_FLAG_DIRECT_SELECT);
    OMPPlus_TargetAddOption(playerid, FOUNDATION_TARGET_ID,
        FOUNDATION_OPTION_TEST, "Run test action");
    OMPPlus_TargetCommit(playerid, FOUNDATION_TARGET_ID);
    SendClientMessage(playerid, 0x74D9FFFF,
        "OpenMP+ target ready. Press ALT within five seconds.");
    return 1;
}

public OnPlayerOpenMPPlusTargetSelect(playerid, targetid, optionid)
{
    if (targetid == FOUNDATION_TARGET_ID && optionid == FOUNDATION_OPTION_TEST)
    {
        SendClientMessage(playerid, 0x9DFF86FF,
            "OpenMP+ target selection validated by the server.");
    }
    return 1;
}
