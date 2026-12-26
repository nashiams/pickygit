#pragma once
#include <string>
#include <string_view>

namespace pickygit {
inline constexpr std::string_view cobra_diff =
    "diff --git a/bash_completions.go b/bash_completions.go\n"
    "index 5b3e855be12d54db5dff598c42bcf843bc295744..c9b43d98fc39a2f12d519e491545f07416f756bc "
    "100644\n"
    "--- a/bash_completions.go\n"
    "+++ b/bash_completions.go\n"
    "@@ -11,7 +11,7 @@ import (\n"
    " )\n"
    " \n"
    " const (\n"
    "-\tBashCompFilenameExt     = \"cobra_annotation_bash_completion_filename_extentions\"\n"
    "+\tBashCompFilenameExt     = \"cobra_annotation_bash_completion_filename_extensions\"\n"
    " \tBashCompCustom          = \"cobra_annotation_bash_completion_custom\"\n"
    " \tBashCompOneRequiredFlag = \"cobra_annotation_bash_completion_one_required_flag\"\n"
    " \tBashCompSubdirsInDir    = \"cobra_annotation_bash_completion_subdirs_in_dir\"\n"
    "diff --git a/cobra_test.go b/cobra_test.go\n"
    "index 881a621de1c88c6fc5dc1b3d7e837156be2931af..f23da7b8966f2ac858367c469fc5d9c4d3d4bb1a "
    "100644\n"
    "--- a/cobra_test.go\n"
    "+++ b/cobra_test.go\n"
    "@@ -919,12 +919,12 @@ func TestRootUnknownCommandSilenced(t *testing.T) {\n"
    " \ts := \"Run 'cobra-test --help' for usage.\\n\"\n"
    " \n"
    " \tif r.Output != \"\" {\n"
    "-\t\tt.Errorf(\"Unexpected response.\\nExpecting to be: \\n\\\"\\\"\\n Got:\\n %q\\n\", "
    "s, r.Output)\n"
    "+\t\tt.Errorf(\"Unexpected response.\\nExpecting to be:\\n %q\\nGot:\\n %q\\n\", s, "
    "r.Output)\n"
    " \t}\n"
    " \n"
    " \tr = noRRSetupTestSilenced(\"--strtwo=a bogus\")\n"
    " \tif r.Output != \"\" {\n"
    "-\t\tt.Errorf(\"Unexpected response.\\nExpecting to be:\\n\\\"\\\"\\nGot:\\n %q\\n\", s, "
    "r.Output)\n"
    "+\t\tt.Errorf(\"Unexpected response.\\nExpecting to be:\\n %q\\nGot:\\n %q\\n\", s, "
    "r.Output)\n"
    " \t}\n"
    " }\n"
    " \n"
    "diff --git a/command.go b/command.go\n"
    "index 083e4ea7f47b52bef8b34e6c5aa53d30436ee926..9521036ffb277bf794545ab2360fa412b28ad25c "
    "100644\n"
    "--- a/command.go\n"
    "+++ b/command.go\n"
    "@@ -993,7 +993,7 @@ func (c *Command) IsHelpCommand() bool {\n"
    " \treturn true\n"
    " }\n"
    " \n"
    "-// HasHelpSubCommands determines if a command has any avilable 'help' sub commands\n"
    "+// HasHelpSubCommands determines if a command has any available 'help' sub commands\n"
    " // that need to be shown in the usage/help default template under 'additional help\n"
    " // topics'\n"
    " func (c *Command) HasHelpSubCommands() bool {\n";

inline std::string shouted_cobra_diff() {
  std::string diff(cobra_diff);
  diff.replace(diff.find("c9b43d98fc39a2f12d519e491545f07416f756bc"), 40,
               "77b34b70571b472aebae97462b60b165cad615b2");
  diff.replace(diff.find("filename_extensions"), 19, "filename_EXTENSIONS");
  return diff;
}
}
