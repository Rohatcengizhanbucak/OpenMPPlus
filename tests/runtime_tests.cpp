#include "test_support.hpp"

#include "openmp_plus/runtime.hpp"

#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace
{
class TestModule final : public omp_plus::Module
{
  public:
    TestModule(std::string moduleName, bool startResult, std::vector<std::string>& events)
        : moduleName_(std::move(moduleName)), startResult_(startResult), events_(events)
    {
    }

    std::string_view name() const override
    {
        return moduleName_;
    }

    bool start() override
    {
        events_.push_back("start:" + moduleName_);
        return startResult_;
    }

    void stop() noexcept override
    {
        events_.push_back("stop:" + moduleName_);
    }

  private:
    std::string moduleName_;
    bool startResult_;
    std::vector<std::string>& events_;
};
} // namespace

void runRuntimeTests()
{
    using namespace omp_plus;

    std::vector<std::string> events;
    Runtime runtime;
    OMP_REQUIRE(runtime.add(std::make_unique<TestModule>("network", true, events)));
    OMP_REQUIRE(runtime.add(std::make_unique<TestModule>("render", false, events)));
    OMP_REQUIRE(!runtime.start());
    OMP_REQUIRE(runtime.state() == Runtime::State::Failed);
    OMP_REQUIRE(events.size() == 4);
    OMP_REQUIRE(events[0] == "start:network");
    OMP_REQUIRE(events[1] == "start:render");
    OMP_REQUIRE(events[2] == "stop:render");
    OMP_REQUIRE(events[3] == "stop:network");

    runtime.stop();
    OMP_REQUIRE(runtime.state() == Runtime::State::Stopped);
}
