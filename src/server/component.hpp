#pragma once

#include "openmp_plus/document_registry.hpp"
#include "openmp_plus/protocol.hpp"
#include "openmp_plus/rate_limiter.hpp"
#include "openmp_plus/session_registry.hpp"
#include "openmp_plus/target_registry.hpp"
#include "openmp_plus/vehicle_registry.hpp"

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
    [[nodiscard]] bool beginTarget(int playerId, std::uint32_t targetId, std::string title,
                                   std::uint16_t lifetimeMilliseconds, std::uint16_t flags);
    [[nodiscard]] bool addTargetOption(int playerId, std::uint32_t targetId,
                                       protocol::TargetOption option);
    [[nodiscard]] bool publishTarget(int playerId, std::uint32_t targetId);
    [[nodiscard]] bool clearTarget(int playerId);
    [[nodiscard]] bool beginDocument(int playerId, std::uint32_t documentId, std::string title,
                                     std::uint32_t lifetimeMilliseconds);
    [[nodiscard]] bool addDocumentSlot(int playerId, std::uint32_t documentId,
                                       protocol::UiDocumentSlot slot);
    [[nodiscard]] bool addDocumentAction(int playerId, std::uint32_t documentId,
                                         protocol::UiDocumentAction action);
    [[nodiscard]] bool publishDocument(int playerId, std::uint32_t documentId);
    [[nodiscard]] bool closeDocument(int playerId);
    [[nodiscard]] bool setVehicleState(int playerId, protocol::VehicleState state);
    [[nodiscard]] bool clearVehicleState(int playerId);
    [[nodiscard]] std::uint64_t playerCapabilities(int playerId) const;
    [[nodiscard]] std::string pawnString(AMX* amx, cell address, std::size_t maximumBytes) const;
    [[nodiscard]] bool writePawnVersion(AMX* amx, cell majorAddress,
                                        cell minorAddress, cell patchAddress) const;

  private:
    [[nodiscard]] bool handleHello(IPlayer& player, const protocol::Frame& frame);
    [[nodiscard]] bool handlePing(IPlayer& player, const protocol::Frame& frame);
    [[nodiscard]] bool handleTargetMode(IPlayer& player, const protocol::Frame& frame);
    [[nodiscard]] bool handleTargetSelection(IPlayer& player, const protocol::Frame& frame);
    [[nodiscard]] bool handleDocumentClose(IPlayer& player, const protocol::Frame& frame);
    [[nodiscard]] bool handleDocumentAction(IPlayer& player, const protocol::Frame& frame);
    [[nodiscard]] bool sendApplicationFrame(IPlayer& player, protocol::MessageType message,
                                            std::span<const std::uint8_t> payload);
    [[nodiscard]] bool sendFrame(IPlayer& player, const protocol::FrameHeader& header,
                                 std::span<const std::uint8_t> payload);
    void notifyReady(int playerId);
    void notifyTargetMode(int playerId, std::uint32_t targetId, bool opened);
    void notifyTargetSelection(int playerId, std::uint32_t targetId, std::uint32_t optionId);
    void notifyDocumentAction(int playerId,
                              const protocol::UiDocumentActionRequest& request);

    static OpenMPPlusComponent* instance_;

    ICore* core_{};
    IPawnComponent* pawn_{};
    SessionRegistry sessions_;
    TargetRegistry targets_;
    DocumentRegistry documents_;
    VehicleRegistry vehicles_;
    RateLimiter rateLimiter_;
    std::vector<IPawnScript*> scripts_;
};
} // namespace omp_plus::server
