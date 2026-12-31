#include <gtest/gtest.h>

#include <sstream>
#include <stdexcept>
#include <string>

#include "workload.h"

namespace {

std::vector<Job> parse(const std::string& text) {
    std::istringstream in(text);
    return read_jobs(in);
}

TEST(Workload, ParsesJobsAndSkipsHeaderCommentsAndBlanks) {
    const auto jobs = parse("pid,priority,burst,arrival\r\n# note\n\n1,2,30,40\r\n 2 , 0 , 5\n");
    ASSERT_EQ(jobs.size(), 2u);
    EXPECT_EQ(jobs[0].pid, 1);
    EXPECT_EQ(jobs[0].priority, 2);
    EXPECT_EQ(jobs[0].burst, 30);
    EXPECT_EQ(jobs[0].arrival, 40);
    EXPECT_EQ(jobs[1].burst, 5);
    EXPECT_EQ(jobs[1].arrival, 0);
}

TEST(Workload, RejectsMalformedLines) {
    for (const char* bad : {"1,2", "1,2,3,4,5", "1,2,3,", "1,x,3", "1,2,3ms", "1,,3",
                            "1,2,99999999999", "1,2,0", "1,-1,5"}) {
        EXPECT_THROW(parse(bad), std::invalid_argument) << bad;
    }
}

TEST(Workload, ErrorsNameTheLine) {
    try {
        parse("1,0,5\nbroken\n");
        FAIL() << "expected an exception";
    } catch (const std::invalid_argument& error) {
        EXPECT_NE(std::string(error.what()).find("line 2"), std::string::npos);
    }
}

}  // namespace
