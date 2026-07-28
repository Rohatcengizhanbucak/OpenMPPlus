#pragma once

#include "openmp_plus/target_controller.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace omp_plus
{
struct TargetUiOption
{
    std::uint32_t id{};
    bool enabled{};
    std::string label;

    friend bool operator==(const TargetUiOption&, const TargetUiOption&) = default;
};

struct TargetUiModel
{
    bool active{};
    bool menuOpen{};
    bool promptVisible{};
    std::uint64_t contextId{};
    std::uint32_t targetId{};
    std::string title;
    std::string primaryAction;
    std::vector<TargetUiOption> options;

    friend bool operator==(const TargetUiModel&, const TargetUiModel&) = default;
};

struct TargetUiSelection
{
    std::uint64_t contextId{};
    std::uint32_t targetId{};
    std::uint32_t optionId{};

    friend bool operator==(const TargetUiSelection&, const TargetUiSelection&) = default;
};

[[nodiscard]] TargetUiModel makeTargetUiModel(const TargetController::Snapshot& snapshot);
[[nodiscard]] bool isTargetUiSelectionAllowed(const TargetController::Snapshot& snapshot,
                                              const TargetUiSelection& selection);
} // namespace omp_plus
