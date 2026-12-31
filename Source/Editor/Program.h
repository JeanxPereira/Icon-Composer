#pragma once

// The program's windows, each over a document, and what is asked of the person about its files.

#include "Editor/Export.h"
#include "Editor/Views.h"

#include <GlassierApp/Application.h>

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace IconComposer {

// What a window asks of the program it is in. A window alone, with no program behind it, has none of them.
struct Actions {
    std::function<void()> create;                                    // a window over a new document
    std::function<void(const std::filesystem::path&)> open;          // or over a file's
    std::function<void()> close, closeNow, quit;                     // this window, asking first or not; and all of them
    std::function<void()> named;                                     // the document has another name
    std::function<void(std::function<void()>)> perform;              // on the windows' thread, from any
};

void OpenDocument(const Desk& desk);                              // the person chooses it
void SaveDocument(const Desk& desk, std::function<void()> then = {});
void SaveDocumentAs(const Desk& desk, std::function<void()> then = {});
// One is written where the person says; more in a folder made where they do.
void ExportPictures(const Desk& desk, std::vector<ExportPicture> pictures);
// The icon as it is shown, or the pictures of the layer selected, to the system's clipboard.
void CopyIconAsImage(const Desk& desk);
void CopyLayerImage(const Desk& desk);

int RunProgram(int argc, char** argv);

} // namespace IconComposer
