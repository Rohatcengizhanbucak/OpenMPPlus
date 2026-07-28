#pragma once

#include <memory>
#include <string_view>
#include <vector>

namespace omp_plus
{
class Module
{
  public:
    virtual ~Module() = default;
    [[nodiscard]] virtual std::string_view name() const = 0;
    [[nodiscard]] virtual bool start() = 0;
    virtual void stop() noexcept = 0;
};

class Runtime
{
  public:
    enum class State
    {
        Stopped,
        Starting,
        Running,
        Stopping,
        Failed
    };

    [[nodiscard]] bool add(std::unique_ptr<Module> module);
    [[nodiscard]] bool start();
    void stop() noexcept;

    [[nodiscard]] State state() const;
    [[nodiscard]] std::size_t moduleCount() const;

  private:
    std::vector<std::unique_ptr<Module>> modules_;
    std::size_t startedModules_{};
    State state_{State::Stopped};
};
} // namespace omp_plus
