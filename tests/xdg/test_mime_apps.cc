#include <gtest/gtest.h>

#include <sys/stat.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "spawn.h"
#include "xdg/mime_apps.h"

namespace fs = std::filesystem;
using tiny::xdg::Application;
using tiny::xdg::DefaultKind;
using Strings = std::vector<std::string>;

namespace {

Application app(const std::string& id, const Strings& mime_types)
{
    Application a;
    a.id = id;
    a.entry.name = id;
    a.entry.mime_types = mime_types;
    return a;
}

class MimeAppsTest : public ::testing::Test {
  protected:
    void SetUp() override
    {
        root = fs::temp_directory_path() /
               ("tiny-mime" + std::to_string(getpid()));
        fs::remove_all(root);
        fs::create_directories(root);
    }

    void TearDown() override { fs::remove_all(root); }

    //! A file under the root, its path
    std::string write(const std::string& name, const std::string& text)
    {
        const fs::path file = root / name;
        fs::create_directories(file.parent_path());
        std::ofstream(file) << text;
        return file.string();
    }

    fs::path root;
};

const Strings dir_type = {"inode/directory"};

} // namespace

TEST(MimeAppsFilesTest, the_files_go_by_priority_with_the_desktop_first)
{
    EXPECT_EQ(tiny::xdg::mimeapps_files({"/c1", "/c2"}, {"/d1"}, "TINY:Other"),
              (Strings{"/c1/tiny-mimeapps.list", "/c1/other-mimeapps.list",
                       "/c1/mimeapps.list", "/c2/tiny-mimeapps.list",
                       "/c2/other-mimeapps.list", "/c2/mimeapps.list",
                       "/d1/applications/tiny-mimeapps.list",
                       "/d1/applications/other-mimeapps.list",
                       "/d1/applications/mimeapps.list"}));
}

TEST(MimeAppsFilesTest, no_desktop_is_the_plain_files_only)
{
    EXPECT_EQ(tiny::xdg::mimeapps_files({"/c"}, {"/d"}, ""),
              (Strings{"/c/mimeapps.list", "/d/applications/mimeapps.list"}));
}

TEST_F(MimeAppsTest, the_default_of_the_first_file_wins)
{
    const Strings files = {write("a/mimeapps.list",
                                 "[Default Applications]\n"
                                 "inode/directory=two.desktop;one.desktop;\n"),
                           write("b/mimeapps.list",
                                 "[Default Applications]\n"
                                 "inode/directory=one.desktop\n")};
    const std::vector<Application> apps = {app("one.desktop", dir_type),
                                           app("two.desktop", dir_type)};
    EXPECT_EQ(tiny::xdg::default_application(files, apps, "inode/directory"),
              "two.desktop");
}

TEST_F(MimeAppsTest, a_default_that_is_not_installed_is_skipped)
{
    const Strings files = {write("a/mimeapps.list",
                                 "[Default Applications]\n"
                                 "inode/directory=gone.desktop;one.desktop\n")};
    const std::vector<Application> apps = {app("one.desktop", {})};
    EXPECT_EQ(tiny::xdg::default_application(files, apps, "inode/directory"),
              "one.desktop");
}

TEST_F(MimeAppsTest, an_added_association_comes_before_the_first_that_lists_it)
{
    const Strings files = {write("a/mimeapps.list",
                                 "[Added Associations]\n"
                                 "inode/directory=two.desktop\n")};
    const std::vector<Application> apps = {app("one.desktop", dir_type),
                                           app("two.desktop", {})};
    EXPECT_EQ(tiny::xdg::default_application(files, apps, "inode/directory"),
              "two.desktop");
}

TEST_F(MimeAppsTest, a_removed_association_is_not_the_default)
{
    const Strings files = {write("a/mimeapps.list",
                                 "[Removed Associations]\n"
                                 "inode/directory=one.desktop;\n")};
    const std::vector<Application> apps = {app("one.desktop", dir_type),
                                           app("two.desktop", dir_type)};
    EXPECT_EQ(tiny::xdg::default_application(files, apps, "inode/directory"),
              "two.desktop");
}

TEST_F(MimeAppsTest, without_files_the_first_application_that_lists_the_type)
{
    const std::vector<Application> apps = {app("a.desktop", {"text/plain"}),
                                           app("b.desktop", dir_type),
                                           app("c.desktop", dir_type)};
    EXPECT_EQ(tiny::xdg::default_application({"/nonexistent/mimeapps.list"},
                                             apps, "inode/directory"),
              "b.desktop");
}

TEST_F(MimeAppsTest, nothing_opens_the_type)
{
    EXPECT_EQ(tiny::xdg::default_application(
                      {}, {app("a.desktop", {"text/plain"})}, "image/png"),
              "");
}

TEST(MimeAppsApplicationsTest, the_applications_that_list_a_type_in_order)
{
    const std::vector<Application> apps = {app("a.desktop", {"image/png"}),
                                           app("b.desktop", {"text/plain"}),
                                           app("c.desktop", {"image/png"})};
    const auto found = tiny::xdg::applications_for(apps, "image/png");
    ASSERT_EQ(found.size(), 2U);
    EXPECT_EQ(found[0]->id, "a.desktop");
    EXPECT_EQ(found[1]->id, "c.desktop");
}

TEST(MimeAppsIdTest, an_id_is_a_name_of_a_desktop_file)
{
    EXPECT_TRUE(tiny::xdg::valid_desktop_id("firefox.desktop"));
    EXPECT_TRUE(tiny::xdg::valid_desktop_id("kde-okular.desktop"));
    EXPECT_FALSE(tiny::xdg::valid_desktop_id(""));
    EXPECT_FALSE(tiny::xdg::valid_desktop_id(".desktop"));
    EXPECT_FALSE(tiny::xdg::valid_desktop_id("firefox"));
    EXPECT_FALSE(tiny::xdg::valid_desktop_id("a/b.desktop"));
    EXPECT_FALSE(tiny::xdg::valid_desktop_id("a;b.desktop"));
    EXPECT_FALSE(tiny::xdg::valid_desktop_id("a b.desktop"));
    EXPECT_FALSE(tiny::xdg::valid_desktop_id("a\nb.desktop"));
    EXPECT_FALSE(tiny::xdg::valid_desktop_id("-x.desktop"));
}

TEST(MimeAppsKindTest, the_first_type_is_the_one_that_is_asked)
{
    EXPECT_EQ(tiny::xdg::default_kind_types(DefaultKind::FileManager).front(),
              "inode/directory");
    EXPECT_EQ(tiny::xdg::default_kind_types(DefaultKind::WebBrowser).front(),
              "x-scheme-handler/http");
    EXPECT_EQ(tiny::xdg::default_kind_types(DefaultKind::ImageViewer).front(),
              "image/png");
}

// The call of xdg-mime: a script of the test stands in for it

TEST_F(MimeAppsTest, xdg_mime_gets_the_application_and_the_types_it_opens)
{
    const std::string log = (root / "args").string();
    const std::string program =
            write("xdg-mime", "#!/bin/sh\necho \"$@\" > '" + log + "'\n");
    chmod(program.c_str(), 0755);

    std::string error;
    EXPECT_TRUE(tiny::xdg::set_default_application(
            app("viewer.desktop", {"image/png", "text/plain", "image/webp"}),
            DefaultKind::ImageViewer, program, &error))
            << error;
    std::ifstream in(log);
    std::string args;
    std::getline(in, args);
    EXPECT_EQ(args, "default viewer.desktop image/png image/webp");
}

TEST_F(MimeAppsTest, a_failing_xdg_mime_is_an_error)
{
    const std::string program = write("xdg-mime", "#!/bin/sh\nexit 3\n");
    chmod(program.c_str(), 0755);

    std::string error;
    EXPECT_FALSE(tiny::xdg::set_default_application(app("a.desktop", dir_type),
                                                    DefaultKind::FileManager,
                                                    program, &error));
    EXPECT_NE(error.find("failed"), std::string::npos);
}

TEST_F(MimeAppsTest, a_missing_xdg_mime_is_an_error)
{
    std::string error;
    EXPECT_FALSE(tiny::xdg::set_default_application(
            app("a.desktop", dir_type), DefaultKind::FileManager,
            (root / "nothing").string(), &error));
    EXPECT_FALSE(error.empty());
}

TEST_F(MimeAppsTest, an_application_that_opens_no_type_of_the_kind_is_refused)
{
    const std::string program = write("xdg-mime", "#!/bin/sh\nexit 0\n");
    chmod(program.c_str(), 0755);

    std::string error;
    EXPECT_FALSE(tiny::xdg::set_default_application(
            app("a.desktop", {"text/plain"}), DefaultKind::WebBrowser, program,
            &error));
    EXPECT_NE(error.find("a.desktop"), std::string::npos);
}

TEST_F(MimeAppsTest, an_id_that_xdg_mime_could_mistake_is_refused)
{
    const std::string program = write("xdg-mime", "#!/bin/sh\nexit 0\n");
    chmod(program.c_str(), 0755);

    std::string error;
    EXPECT_FALSE(tiny::xdg::set_default_application(app("-x.desktop", dir_type),
                                                    DefaultKind::FileManager,
                                                    program, &error));
}

TEST_F(MimeAppsTest, a_handler_of_sigchld_that_collects_the_child_is_no_problem)
{
    tiny::reap_children();
    const std::string program = write("xdg-mime", "#!/bin/sh\nexit 0\n");
    chmod(program.c_str(), 0755);

    std::string error;
    for (int i = 0; i < 20; ++i) {
        EXPECT_TRUE(tiny::xdg::set_default_application(
                app("a.desktop", dir_type), DefaultKind::FileManager, program,
                &error))
                << error;
    }
}
