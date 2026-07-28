#include <open.mp>
#include <openmp_plus>

#define FOUNDATION_TARGET_ID (1001)
#define FOUNDATION_OPTION_TEST (1)
#define FOUNDATION_DOCUMENT_STORAGE (2001)
#define FOUNDATION_SLOT_WATER (1)
#define FOUNDATION_SLOT_LOCKED (2)
#define FOUNDATION_ACTION_TAKE_WATER (1)
#define FOUNDATION_ACTION_TAKE_LOCKED (2)
#define FOUNDATION_ACTION_CLOSE (3)
#define FOUNDATION_VEHICLE_ID (411)

static ShowFoundationTarget(playerid)
{
    OMPPlus_TargetBegin(playerid, FOUNDATION_TARGET_ID, "OpenMP+ Target",
        30000);
    OMPPlus_TargetAddOption(playerid, FOUNDATION_TARGET_ID,
        FOUNDATION_OPTION_TEST, "Run test action");
    OMPPlus_TargetCommit(playerid, FOUNDATION_TARGET_ID);
    SendClientMessage(playerid, 0x74D9FFFF,
        "OpenMP+ target ready. Press ALT, then click the action within 30 seconds.");
}

static ShowFoundationStorage(playerid)
{
    OMPPlus_DocumentBegin(playerid, FOUNDATION_DOCUMENT_STORAGE,
        "Desert Eagle Storage", 30000);
    OMPPlus_DocumentAddSlot(playerid, FOUNDATION_DOCUMENT_STORAGE,
        FOUNDATION_SLOT_WATER, "Backpack slot", "Water bottle x2");
    OMPPlus_DocumentAddSlot(playerid, FOUNDATION_DOCUMENT_STORAGE,
        FOUNDATION_SLOT_LOCKED, "Locked slot", "Desert Eagle", false);
    OMPPlus_DocumentAddAction(playerid, FOUNDATION_DOCUMENT_STORAGE,
        FOUNDATION_ACTION_TAKE_WATER, FOUNDATION_SLOT_WATER, "Take water",
        true, OMPPLUS_UI_ACTION_CLOSE_ON_SUCCESS);
    OMPPlus_DocumentAddAction(playerid, FOUNDATION_DOCUMENT_STORAGE,
        FOUNDATION_ACTION_TAKE_LOCKED, FOUNDATION_SLOT_LOCKED, "Take locked item",
        false, OMPPLUS_UI_ACTION_CLOSE_ON_SUCCESS);
    OMPPlus_DocumentAddAction(playerid, FOUNDATION_DOCUMENT_STORAGE,
        FOUNDATION_ACTION_CLOSE, 0, "Close", true,
        OMPPLUS_UI_ACTION_CLOSE_ON_SUCCESS);
    OMPPlus_DocumentCommit(playerid, FOUNDATION_DOCUMENT_STORAGE);
    SendClientMessage(playerid, 0x74D9FFFF,
        "OpenMP+ server-owned storage opened for 30 seconds.");
}

static ShowFoundationVehicle(playerid)
{
    OMPPlus_VehicleSetState(playerid, FOUNDATION_VEHICLE_ID, 87, 42, 134,
        OMPPLUS_VEHICLE_FLAG_ENGINE | OMPPLUS_VEHICLE_FLAG_LIGHTS, 30000);
    SendClientMessage(playerid, 0x74D9FFFF,
        "OpenMP+ vehicle HUD published for 30 seconds.");
}

main()
{
    new major, minor, patch;
    OMPPlus_GetVersion(major, minor, patch);
    printf("OpenMP+ API %d, protocol %d, version %d.%d.%d",
        OMPPlus_GetApiVersion(), OMPPlus_GetProtocolVersion(),
        major, minor, patch);
}

public OnFilterScriptInit()
{
    printf("OpenMP+ target demo loaded.");
    return 1;
}

public OnPlayerOpenMPPlusReady(playerid)
{
    printf("OpenMP+ ready for player %d.", playerid);
    ShowFoundationTarget(playerid);
    return 1;
}

public OnPlayerCommandText(playerid, cmdtext[])
{
    if (!strcmp(cmdtext, "/omptarget", true))
    {
        ShowFoundationTarget(playerid);
        return 1;
    }
    if (!strcmp(cmdtext, "/ompstorage", true))
    {
        ShowFoundationStorage(playerid);
        return 1;
    }
    if (!strcmp(cmdtext, "/ompvehicle", true))
    {
        ShowFoundationVehicle(playerid);
        return 1;
    }
    if (!strcmp(cmdtext, "/ompvehicleoff", true))
    {
        OMPPlus_VehicleClear(playerid);
        return 1;
    }
    return 0;
}

public OnPlayerOpenMPPlusDocumentAction(playerid, documentid, actionid,
    slotid, const payload[])
{
    if (documentid != FOUNDATION_DOCUMENT_STORAGE)
        return 1;

    if (actionid == FOUNDATION_ACTION_TAKE_WATER &&
        slotid == FOUNDATION_SLOT_WATER && !strlen(payload))
    {
        SendClientMessage(playerid, 0x9DFF86FF,
            "Storage action validated: water was taken from the allowed slot.");
    }
    else if (actionid == FOUNDATION_ACTION_CLOSE && slotid == 0)
    {
        SendClientMessage(playerid, 0xB7CBC7FF,
            "Storage document closed by a validated server action.");
    }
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
