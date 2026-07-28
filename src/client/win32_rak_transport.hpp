#pragma once

#include "openmp_plus/client_transport.hpp"
#include "openmp_plus/samp_profile.hpp"

#include <Windows.h>

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

namespace omp_plus::client
{
class Win32RakTransport final : public IClientTransport
{
  public:
    Win32RakTransport() = default;
    ~Win32RakTransport() override;

    [[nodiscard]] TransportSnapshot refresh() override;
    [[nodiscard]] bool send(std::span<const std::uint8_t> frame) override;
    [[nodiscard]] bool receive(std::vector<std::uint8_t>& frame) override;
    void stop() noexcept override;
    [[nodiscard]] bool isTextInputActive() const;
    [[nodiscard]] static bool isGameFocused();

  private:
    struct PlayerId
    {
        unsigned int binaryAddress;
        unsigned short port;
    };

    struct NetworkId
    {
        PlayerId playerId;
        unsigned short localSystemId;
    };

    struct RpcParameters
    {
        unsigned char* input;
        unsigned int numberOfBitsOfData;
        PlayerId sender;
    };

    // RakNet 3 BitStream's leading ABI fields. The view borrows frame storage for the
    // duration of the synchronous RPC call and therefore must never own or free data.
    struct BorrowedBitStream
    {
        unsigned int numberOfBitsUsed;
        unsigned int numberOfBitsAllocated;
        unsigned int readOffset;
        unsigned char* data;
        bool copyData;
    };
    static_assert(offsetof(BorrowedBitStream, data) == 12);

    using RpcHandler = void(__cdecl*)(RpcParameters*);

    class RakClientInterface
    {
      public:
        virtual ~RakClientInterface() = default;
        virtual bool Connect(const char*, unsigned short, unsigned short, unsigned int, int) = 0;
        virtual void Disconnect(unsigned int, unsigned char = 0) = 0;
        virtual void InitializeSecurity(const char*, const char*) = 0;
        virtual void SetPassword(const char*) = 0;
        virtual bool HasPassword() const = 0;
        virtual bool Send(const char*, int, int, int, char) = 0;
        virtual bool Send(void*, int, int, char) = 0;
        virtual void* Receive() = 0;
        virtual void DeallocatePacket(void*) = 0;
        virtual void PingServer() = 0;
        virtual void PingServer(const char*, unsigned short, unsigned short, bool) = 0;
        virtual int GetAveragePing() = 0;
        virtual int GetLastPing() const = 0;
        virtual int GetLowestPing() const = 0;
        virtual int GetPlayerPing(PlayerId) = 0;
        virtual void StartOccasionalPing() = 0;
        virtual void StopOccasionalPing() = 0;
        virtual bool IsConnected() const = 0;
        virtual unsigned int GetSynchronizedRandomInteger() const = 0;
        virtual bool GenerateCompressionLayer(unsigned int[256], bool) = 0;
        virtual bool DeleteCompressionLayer(bool) = 0;
        virtual void RegisterAsRemoteProcedureCall(int*, RpcHandler) = 0;
        virtual void RegisterClassMemberRPC(int*, void*) = 0;
        virtual void UnregisterAsRemoteProcedureCall(int*) = 0;
        // SA-MP's RakClient vtable stores the raw-data overload before the BitStream overload.
        // Keep distinct names: changing this order sends raw frame memory to the BitStream ABI.
        virtual bool RPCRaw(int*, const char*, unsigned int, int, int, char, bool) = 0;
        virtual bool RPCBitStream(int*, void*, int, int, char, bool) = 0;
        virtual bool RPCTargeted(int*, void*, int, int, char, bool, NetworkId) = 0;
    };

    static void __cdecl onRpc(RpcParameters* parameters);
    void enqueue(RpcParameters& parameters);
    void detach() noexcept;

    [[nodiscard]] static std::uint32_t imageEntryPoint(std::uintptr_t base);
    [[nodiscard]] static bool canRead(std::uintptr_t address, std::size_t size);
    [[nodiscard]] static bool readPointer(std::uintptr_t address, std::uintptr_t& value);
    [[nodiscard]] static bool executable(std::uintptr_t address);
    [[nodiscard]] static bool validateObject(std::uintptr_t address, std::size_t methods);

    static std::atomic<Win32RakTransport*> active_;

    RakClientInterface* client_{};
    const SampProfile* profile_{};
    std::uint64_t generation_{};
    bool connected_{};
    bool registered_{};
    bool firstSendLogged_{};
    int rpcId_{221};
    std::mutex queueMutex_;
    std::deque<std::vector<std::uint8_t>> queue_;
};
} // namespace omp_plus::client
