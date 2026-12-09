#pragma once

namespace cvc::core {

// A unit of work run by the scheduler; implemented by every task of every program (ADR 0020).
class ITask {
public:
    virtual ~ITask() = default;

    // Brings the task to its initial state; returns false if it cannot. The owner calls it on every task, in
    // execution order, before the first step(), and may call it again on a stopped system to restart the task.
    // A task with nothing to prepare returns true.
    [[nodiscard]]
    virtual bool init() noexcept = 0;

    // Does one cycle's worth of work; called once per scheduler cycle.
    virtual void step() = 0;
};

}  // namespace cvc::core
