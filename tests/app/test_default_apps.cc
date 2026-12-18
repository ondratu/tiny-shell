#include <gtest/gtest.h>

#include <sys/stat.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "app/default_apps.h"

namespace fs = std::filesystem;
using tiny::app::application_options;
using tiny::app::default_kind_rows;
using tiny::app::save_default_applications;
using tiny::app::SettingsForm;
using tiny::app::with_default_applications;
using tiny::xdg::Application;
using Strings = std::vector<std::string>;
using Values = SettingsForm::Values;

namespace {

Application app(const std::string& id, const std::string& name,
                const Strings& mime_types, bool hidden = false)
{
    Application a;
    a.id = id;
    a.entry.type = "Application";
    a.entry.exec = "program";
    a.entry.name = name;
    a.entry.mime_types = mime_types;
    a.entry.no_display = hidden;
    return a;
}

const Strings folders = {"inode/directory"};
const Strings web = {"x-scheme-handler/http", "x-scheme-handler/https",
                     "text/html"};

const tiny::app::DefaultKindRow& row_of(SettingsForm::Field field)
{
    for (const auto& row : default_kind_rows) {
        if (row.field == field) {
            return row;
        }
    }
    return default_kind_rows.front();
}

class DefaultAppsTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
        root = fs::temp_directory_path() /
               ("tiny-default-apps" + std::to_string(getpid()));
        fs::remove_all(root);
        fs::create_directories(root);
    }

    void TearDown() override { fs::remove_all(root); }

    std::string write(const std::string& name, const std::string& text)
    {
        const fs::path file = root / name;
        fs::create_directories(file.parent_path());
        std::ofstream(file) << text;
        return file.string();
    }

    //! A program that writes its arguments to `xdg-mime.log` and ends with
    //! the status
    std::string fake_xdg_mime(int status)
    {
        const std::string program = write(
                "xdg-mime", "#!/bin/sh\necho \"$@\" >> '" +
                                    (root / "xdg-mime.log").string() +
                                    "'\nexit " + std::to_string(status) + "\n");
        chmod(program.c_str(), 0755);
        return program;
    }

    std::string log() const
    {
        std::ifstream in(root / "xdg-mime.log");
        return {std::istreambuf_iterator<char>(in),
                std::istreambuf_iterator<char>()};
    }

    fs::path root;
};

} // namespace

TEST(DefaultKindRowsTest, the_three_kinds_have_a_field_each)
{
    ASSERT_EQ(default_kind_rows.size(), 3u);
    EXPECT_EQ(default_kind_rows[0].field, SettingsForm::Field::FileManager);
    EXPECT_EQ(default_kind_rows[1].field, SettingsForm::Field::WebBrowser);
    EXPECT_EQ(default_kind_rows[2].field, SettingsForm::Field::ImageViewer);
    Values v;
    v.*default_kind_rows[1].value = "b.desktop";
    EXPECT_EQ(v.web_browser, "b.desktop");
}

TEST_F(DefaultAppsTest, the_values_have_the_applications_that_the_files_name)
{
    const std::string list =
            write("mimeapps.list", "[Default Applications]\n"
                                   "inode/directory=files.desktop\n"
                                   "x-scheme-handler/http=surf.desktop\n");
    const std::vector<Application> installed = {
            app("files.desktop", "Files", folders),
            app("surf.desktop", "Surf", web)};

    const Values v = with_default_applications(Values{}, {list}, installed);

    EXPECT_EQ(v.file_manager, "files.desktop");
    EXPECT_EQ(v.web_browser, "surf.desktop");
    EXPECT_EQ(v.image_viewer, "");
}

TEST_F(DefaultAppsTest, the_other_values_are_left_as_they_are)
{
    Values before;
    before.font = "Mono";

    EXPECT_EQ(with_default_applications(before, {}, {}).font, "Mono");
}

TEST(ApplicationOptionsTest, the_programs_that_open_the_type_are_offered)
{
    const std::vector<Application> installed = {
            app("a.desktop", "Alpha", web), app("f.desktop", "Files", folders),
            app("b.desktop", "Beta", web)};

    const auto options = application_options(
            row_of(SettingsForm::Field::WebBrowser), installed, "");

    ASSERT_EQ(options.size(), 2u);
    EXPECT_EQ(options[0], (SettingsForm::AppOption{"a.desktop", "Alpha"}));
    EXPECT_EQ(options[1], (SettingsForm::AppOption{"b.desktop", "Beta"}));
}

TEST(ApplicationOptionsTest,
     a_program_that_is_hidden_from_the_menus_is_not_offered)
{
    const std::vector<Application> installed = {
            app("a.desktop", "Alpha", web),
            app("h.desktop", "Helper", web, true)};

    const auto options = application_options(
            row_of(SettingsForm::Field::WebBrowser), installed, "");

    ASSERT_EQ(options.size(), 1u);
    EXPECT_EQ(options[0].first, "a.desktop");
}

TEST(ApplicationOptionsTest, the_default_now_is_offered_even_when_it_is_hidden)
{
    const std::vector<Application> installed = {
            app("a.desktop", "Alpha", web),
            app("h.desktop", "Helper", web, true)};

    const auto options = application_options(
            row_of(SettingsForm::Field::WebBrowser), installed, "h.desktop");

    ASSERT_EQ(options.size(), 2u);
    EXPECT_EQ(options[1], (SettingsForm::AppOption{"h.desktop", "Helper"}));
}

TEST(ApplicationOptionsTest, the_default_that_is_offered_is_not_added_again)
{
    const std::vector<Application> installed = {app("a.desktop", "Alpha", web)};

    EXPECT_EQ(application_options(row_of(SettingsForm::Field::WebBrowser),
                                  installed, "a.desktop")
                      .size(),
              1u);
}

TEST(ApplicationOptionsTest, a_default_that_is_not_installed_is_not_made_up)
{
    EXPECT_TRUE(application_options(row_of(SettingsForm::Field::WebBrowser), {},
                                    "gone.desktop")
                        .empty());
}

TEST(ApplicationOptionsTest, a_default_without_a_name_is_offered_by_its_file)
{
    const std::vector<Application> installed = {
            app("n.desktop", "", web, true)};

    const auto options = application_options(
            row_of(SettingsForm::Field::WebBrowser), installed, "n.desktop");

    ASSERT_EQ(options.size(), 1u);
    EXPECT_EQ(options[0].second, "n.desktop");
}

TEST_F(DefaultAppsTest, only_the_kinds_that_the_user_changed_are_set)
{
    const std::vector<Application> installed = {
            app("files.desktop", "Files", folders),
            app("surf.desktop", "Surf", web)};
    Values before;
    before.file_manager = "files.desktop";
    Values after = before;
    after.web_browser = "surf.desktop";
    std::string why;

    EXPECT_TRUE(save_default_applications(before, after, installed,
                                          fake_xdg_mime(0), why));

    EXPECT_EQ(log(), "default surf.desktop x-scheme-handler/http "
                     "x-scheme-handler/https text/html\n");
}

TEST_F(DefaultAppsTest, nothing_changed_runs_nothing)
{
    const std::vector<Application> installed = {
            app("files.desktop", "Files", folders)};
    Values v;
    v.file_manager = "files.desktop";
    std::string why;

    EXPECT_TRUE(
            save_default_applications(v, v, installed, fake_xdg_mime(0), why));
    EXPECT_EQ(log(), "");
}

TEST_F(DefaultAppsTest, a_kind_left_with_no_choice_is_not_cleared)
{
    Values before;
    before.file_manager = "files.desktop";
    const Values after; // the choice is none
    std::string why;

    EXPECT_TRUE(save_default_applications(before, after, {}, fake_xdg_mime(0),
                                          why));
    EXPECT_EQ(log(), "");
}

TEST_F(DefaultAppsTest, a_program_that_is_not_installed_is_refused)
{
    Values after;
    after.file_manager = "gone.desktop";
    std::string why;

    EXPECT_FALSE(save_default_applications(Values{}, after, {},
                                           fake_xdg_mime(0), why));
    EXPECT_EQ(why, "gone.desktop is not installed.");
    EXPECT_EQ(log(), "");
}

TEST_F(DefaultAppsTest, a_failure_of_xdg_mime_stops_with_its_reason)
{
    const std::vector<Application> installed = {
            app("files.desktop", "Files", folders),
            app("surf.desktop", "Surf", web)};
    Values after;
    after.file_manager = "files.desktop";
    after.web_browser = "surf.desktop";
    std::string why;

    EXPECT_FALSE(save_default_applications(Values{}, after, installed,
                                           fake_xdg_mime(3), why));
    EXPECT_FALSE(why.empty());
    // the first kind failed, so the second was not tried
    EXPECT_EQ(log(), "default files.desktop inode/directory\n");
}

TEST_F(DefaultAppsTest, a_missing_xdg_mime_is_a_failure)
{
    const std::vector<Application> installed = {
            app("files.desktop", "Files", folders)};
    Values after;
    after.file_manager = "files.desktop";
    std::string why;

    EXPECT_FALSE(save_default_applications(Values{}, after, installed,
                                           (root / "nothing").string(), why));
    EXPECT_FALSE(why.empty());
}
