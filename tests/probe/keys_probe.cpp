#include <cstdio>
#include <format>
#include <ftxui/component/app.hpp>
#include <ftxui/component/component.hpp>
#include <ftxui/component/event.hpp>
#include <ftxui/dom/elements.hpp>
#include <string>

#include "core/base.hpp"

bool binary_streams();
void give_keys_to_console();

int main() {
  const bool binary = binary_streams();
  PICKYGIT_ASSERT(binary);
  give_keys_to_console();
  std::string log{};
  ftxui::App app = ftxui::App::TerminalOutput();
  app.HandlePipedInput(false);
  app.TrackMouse(false);
  app.Loop(ftxui::CatchEvent(ftxui::Renderer([] { return ftxui::text("keys"); }),
                             [&app, &log](const ftxui::Event& event) {
                               for (const char byte : event.input()) {
                                 log += std::format("{:02X}", static_cast<unsigned char>(byte));
                               }
                               log += '\n';
                               if (event == ftxui::Event::Character('q')) {
                                 app.Exit();
                               }
                               return true;
                             }));
  const bool written = std::fwrite(log.data(), 1, log.size(), stderr) == log.size();
  return written ? 0 : static_cast<int>(pickygit::Exit::problems);
}
