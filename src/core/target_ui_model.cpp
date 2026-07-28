#include "openmp_plus/target_ui_model.hpp"

#include <algorithm>

namespace omp_plus
{
TargetUiModel makeTargetUiModel(const TargetController::Snapshot& snapshot)
{
    if (!snapshot.active)
        return {};

    TargetUiModel model{
        .active = true,
        .menuOpen = snapshot.menuOpen,
        .promptVisible = snapshot.promptVisible,
        .contextId = snapshot.contextId,
        .targetId = snapshot.targetId,
        .title = snapshot.title,
    };
    model.options.reserve(snapshot.options.size());
    for (const protocol::TargetOption& option : snapshot.options)
    {
        model.options.push_back(
            {.id = option.id, .enabled = option.enabled, .label = option.label});
    }

    const auto primary =
        std::find_if(model.options.begin(), model.options.end(),
                     [](const TargetUiOption& option) { return option.enabled; });
    if (primary != model.options.end())
        model.primaryAction = primary->label;

    return model;
}
} // namespace omp_plus
