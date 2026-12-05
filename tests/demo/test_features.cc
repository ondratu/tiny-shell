#include "helpers.h"

#include <string>
#include <vector>

#include "demo/command.h"
#include "demo/features.h"

using namespace tiny::demo;

TEST(DemoFeaturesTest, every_control_of_the_window_runs_a_command)
{
    Features features(nullptr);
    std::vector<std::string> commands;
    for (const Row& row : features.rows()) {
        for (const Row::Action& action : row.actions) {
            commands.push_back(action.command);
        }
        const Row::Toggle toggle = row.toggle.value_or(Row::Toggle{});
        if (row.toggle) {
            commands.push_back(toggle.on);
            commands.push_back(toggle.off);
            EXPECT_FALSE(toggle.is_on()) << row.title;
        }
    }
    EXPECT_GT(commands.size(), 5u);
    for (const std::string& command : commands) {
        std::vector<Statement> statements;
        std::string error;
        ASSERT_TRUE(parse_script(command, statements, error)) << command;
        ASSERT_EQ(statements.size(), 1u) << command;
        EXPECT_TRUE(features.registry.resolve(statements.front(), error))
                << command << ": " << error;
    }
}

TEST(DemoFeaturesTest, a_click_prints_the_reply_as_a_script_does)
{
    const Features features(nullptr);
    std::vector<std::string> lines;
    std::vector<Outcome> results;
    for (const char* command : {"inhibit state", "nonsense", "a; b"}) {
        features.click(
                command,
                [&lines](const std::string& line) { lines.push_back(line); },
                [&results](const Result& result) {
                    results.push_back(result.outcome);
                });
    }
    EXPECT_EQ(results, (std::vector<Outcome>{Outcome::Ok, Outcome::Error,
                                             Outcome::Error}));
    ASSERT_EQ(lines.size(), 3u);
    EXPECT_EQ(lines[0], R"({"command":"inhibit state","status":"ok",)"
                        R"("data":{"inhibited":false}})");
    EXPECT_NE(lines[1].find(R"("command":"nonsense")"), std::string::npos);
}
