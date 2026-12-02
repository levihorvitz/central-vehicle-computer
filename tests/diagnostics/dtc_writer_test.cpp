#include <array>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>

#include <gtest/gtest.h>
#include <unistd.h>

#include "diagnostics/dtc.hpp"
#include "diagnostics/dtc_file.hpp"
#include "diagnostics/dtc_store.hpp"
#include "diagnostics/dtc_writer.hpp"

using namespace std::chrono_literals;
using cvc::diagnostics::CDtcFile;
using cvc::diagnostics::CDtcWriter;
using cvc::diagnostics::ELoadResult;
using cvc::diagnostics::makeDtc;
using cvc::diagnostics::SDtcRecord;
using cvc::diagnostics::SDtcSnapshot;

namespace {

SDtcSnapshot oneRecord(std::uint16_t digits) {
    SDtcSnapshot snapshot;
    snapshot.records[0] = SDtcRecord{makeDtc('P', digits), 1000, 1000, 1U};
    snapshot.count = 1U;
    return snapshot;
}

// Offers until the writer takes the snapshot, as the DTC recorder does in every cycle. offer() only tries
// the lock, so it is refused while the writer thread holds it, for example while the thread starts.
bool offerUntilTaken(CDtcWriter& writer, const SDtcSnapshot& snapshot) {
    for (int i = 0; i < 1000; ++i) {
        if (writer.offer(snapshot)) {
            return true;
        }
        std::this_thread::sleep_for(1ms);
    }
    return false;
}

class CDtcWriterTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::array<char, 64> pattern{};
        std::snprintf(pattern.data(), pattern.size(), "/tmp/cvc_dtc_writer_XXXXXX");
        ASSERT_NE(::mkdtemp(pattern.data()), nullptr);
        directory_ = pattern.data();
        path_ = directory_ + "/dtcs.txt";
    }

    void TearDown() override {
        std::remove(path_.c_str());
        ::rmdir(directory_.c_str());
    }

    std::string directory_;
    std::string path_;
};

}  // namespace

// SW_DIAG_004
TEST_F(CDtcWriterTest, WritesAnOfferedSnapshot) {
    const CDtcFile file(path_.c_str());
    CDtcWriter writer(file);
    ASSERT_TRUE(writer.start());

    ASSERT_TRUE(offerUntilTaken(writer, oneRecord(0x0217U)));
    for (int i = 0; i < 200 && writer.writes() == 0U; ++i) {
        std::this_thread::sleep_for(5ms);
    }
    writer.stop();

    SDtcSnapshot loaded;
    ASSERT_EQ(file.load(loaded), ELoadResult::kLoaded);
    ASSERT_EQ(loaded.count, 1U);
    EXPECT_EQ(loaded.records[0].code, makeDtc('P', 0x0217U));
    EXPECT_EQ(writer.failedWrites(), 0U);
}

// SW_DIAG_004
TEST_F(CDtcWriterTest, StopWritesTheLastOfferedSnapshot) {
    const CDtcFile file(path_.c_str());
    CDtcWriter writer(file);
    ASSERT_TRUE(writer.start());

    ASSERT_TRUE(offerUntilTaken(writer, oneRecord(0x1001U)));
    ASSERT_TRUE(offerUntilTaken(writer, oneRecord(0x1002U)));
    writer.stop();

    SDtcSnapshot loaded;
    ASSERT_EQ(file.load(loaded), ELoadResult::kLoaded);
    ASSERT_EQ(loaded.count, 1U);
    EXPECT_EQ(loaded.records[0].code, makeDtc('P', 0x1002U));
}

// SW_DIAG_004
TEST_F(CDtcWriterTest, CountsAFailedWrite) {
    const CDtcFile file("/nonexistent_cvc_directory/dtcs.txt");
    CDtcWriter writer(file);
    ASSERT_TRUE(writer.start());

    ASSERT_TRUE(offerUntilTaken(writer, oneRecord(0x0217U)));
    writer.stop();

    EXPECT_EQ(writer.failedWrites(), 1U);
}

// SW_DIAG_004
TEST_F(CDtcWriterTest, CannotStartTwice) {
    const CDtcFile file(path_.c_str());
    CDtcWriter writer(file);
    ASSERT_TRUE(writer.start());

    EXPECT_FALSE(writer.start());
}
