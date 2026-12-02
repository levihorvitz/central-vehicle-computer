#pragma once

#include "drive_log/drive_record.hpp"

namespace cvc::drive_log {

// Takes the records of the drives, in order. Called on the logic thread; must not wait.
class IDriveRecordSink {
public:
    virtual ~IDriveRecordSink() = default;

    // Returns false when the record could not be taken (the writer is behind); it is then lost.
    [[nodiscard]]
    virtual bool push(const SDriveRecord& record) noexcept = 0;
};

}  // namespace cvc::drive_log
