// IconComposer [document.icon]: the document in its window, a new one when none is given. Check.cpp has what looks at it.
#include "Editor/Open.h"

#include <GlassierApp/App.h>
#include <GlassierApp/ViewWindow.h>

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

int main(int argc, char** argv) {
    using namespace IconComposer;
    std::filesystem::path file;
    for (int i = 1; i < argc; ++i)
        if (std::string_view(argv[i]).ends_with(".icon")) file = argv[i];
    std::string error;
    std::optional<IconDocument> document;
    if (!file.empty() && !(document = IconDocument::Open(file, &error))) return Glassier::App::ReportFailure("Icon Composer", error), 1;
    return Glassier::App::RunView(argc, argv, EditorWindowOptions(), EditorWindow{MakeDesk(document ? std::move(*document) : IconDocument::New(), std::move(file), Glassier::App::FindAssets())});
}
