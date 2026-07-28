#include "openmp_plus/runtime.hpp"

#include <algorithm>

namespace omp_plus
{
bool Runtime::add(std::unique_ptr<Module> module)
{
    if (!module || state_ != State::Stopped)
        return false;

    const auto duplicate = std::find_if(modules_.begin(), modules_.end(),
                                        [&module](const std::unique_ptr<Module>& existing)
                                        { return existing->name() == module->name(); });

    if (duplicate != modules_.end())
        return false;

    modules_.push_back(std::move(module));
    return true;
}

bool Runtime::start()
{
    if (state_ != State::Stopped)
        return false;

    state_ = State::Starting;
    startedModules_ = 0;

    for (const std::unique_ptr<Module>& module : modules_)
    {
        if (!module->start())
        {
            state_ = State::Failed;
            module->stop();
            while (startedModules_ > 0)
            {
                --startedModules_;
                modules_[startedModules_]->stop();
            }
            return false;
        }
        ++startedModules_;
    }

    state_ = State::Running;
    return true;
}

void Runtime::stop() noexcept
{
    if (state_ != State::Running && state_ != State::Failed)
        return;

    state_ = State::Stopping;
    while (startedModules_ > 0)
    {
        --startedModules_;
        modules_[startedModules_]->stop();
    }
    state_ = State::Stopped;
}

Runtime::State Runtime::state() const
{
    return state_;
}

std::size_t Runtime::moduleCount() const
{
    return modules_.size();
}
} // namespace omp_plus
