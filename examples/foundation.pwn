#include <open.mp>
#include <openmp_plus>

main()
{
    printf("OpenMP+ protocol version: %d", OMPPlus_GetProtocolVersion());
}

public OnPlayerOpenMPPlusReady(playerid)
{
    printf("OpenMP+ ready for player %d.", playerid);
    return 1;
}
