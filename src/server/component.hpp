#pragma once

#include "openmp_plus/protocol.hpp"
#include "openmp_plus/rate_limiter.hpp"
#include "openmp_plus/session_registry.hpp"

#include <Server/Components/Pawn/pawn.hpp>
#include <bitstream.hpp>
#include <sdk.hpp>

#include <vector>

namespace omp_plus::server
{
extern AMX_NATIVE_INFO OpenMPPlusNatives[];

class OpenMPPlusComponent final : public IComponent,
                                  public PlayerConnectEventHandler,
                                  public PawnEventHandler,
                                  public SingleNetworkInEventHandler
{
  public:
    PROVIDE_UID(0x4F4D50504C555331);

    OpenMPPlusComponent();
    ~OpenMPPlusComponent() override;

    static OpenMPPlusComponent* instance();

    StringView componentName() const override;
    SemanticVersion componentVersion() const override;
    void onLoad(ICore* core) override;
    void onInit(IComponentList* components) override;
    void onReady() override;
    void onFree(IComponent* component) override;
    void free() override;
    void reset() override;

    void onPlayerConnect(IPlayer& player) override;
    void onPlayerDisconnect(IPlayer& player, PeerDisconnectReason reason) override;
    void onAmxLoad(IPawnScript& script) override;
    void onAmxUnload(IPawnScript& script) override;
    bool onReceive(IPlayer& player, NetworkBitStream& stream) override;

    [[nodiscard]] bool isReady(int playerId) const;

  private:
    [[nodiscard]] bool handleHello(IPlayer& player, const protocol::Frame& frame);
    [[nodiscard]] bool handlePing(IPlayer& player, const protocol::Frame& frame);
    [[nodiscard]] bool sendFrame(IPlayer& player, const protocol::FrameHeader& header,
                                 std::span<const std::uint8_t> payload);
    void notifyReady(int playerId);

    static OpenMPPlusComponent* instance_;

    ICore* core_{};
    IPawnComponent* pawn_{};
    SessionRegistry sessions_;
    RateLimiter rateLimiter_;
    std::vector<IPawnScript*> scripts_;
};
} // namespace omp_plus::server
