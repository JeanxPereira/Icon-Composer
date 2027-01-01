#include "Editor/Program.h"

#include "Editor/Commands.h"
#include "Editor/Open.h"
#include "Editor/Settings.h"

#include <Glassier/Platform/Clipboard.h>
#include <Glassier/Platform/FileChooser.h>
#include <Glassier/Window/WindowHost.h>
#include <GlassierApp/App.h>

#include <algorithm>
#include <mutex>
#include <optional>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>

namespace IconComposer {

namespace {

namespace fs = std::filesystem;
namespace App = Glassier::App;

constexpr double kTitleBar = 52.0;
const std::vector<Glassier::Platform::FileKind> kDocument{{"Icon Composer Document", {"icon"}}}, kPng{{"PNG", {"png"}}};

fs::path PathOf(const std::string& name) { return {std::u8string(name.begin(), name.end())}; }

void Fail(Editor& editor, std::string why) {
    editor.failure = std::move(why), editor.asking = Question::Failed;
    editor.Tell();
}

// A dialog of the system's, which holds the thread it is on, and what is done with the answer. A window has one at a time.
void Choose(const Desk& desk, std::function<std::optional<fs::path>(std::string*)> ask, std::function<void(fs::path)> chosen) {
    if (!desk.actions || std::exchange(*desk.choosing, true)) return;
    std::thread([desk, ask = std::move(ask), chosen = std::move(chosen)] {
        std::string error;
        std::optional<fs::path> path = ask(&error);
        desk.actions->perform([desk, chosen, path = std::move(path), error] {
            *desk.choosing = false;
            if (path) chosen(*path);
            else if (!error.empty()) Fail(*desk.editor, error);
        });
    }).detach();
}

// Drawn apart from the window's own pictures, and told on its thread.
void DrawApart(const Desk& desk, IconDocument document, Asked asked, std::function<void(const IconPicture&)> drawn) {
    if (!desk.actions) return;
    std::thread([desk, document = std::move(document), asked, drawn = std::move(drawn)] {
        const auto picture = std::make_shared<const IconPicture>(IconDrawer().Draw(document, asked));
        desk.actions->perform([desk, drawn, picture] {
            if (picture->error.empty()) drawn(*picture);
            else Fail(*desk.editor, picture->error);
        });
    }).detach();
}

} // namespace

void OpenDocument(const Desk& desk) {
    // A document is a folder.
    Choose(desk, [](std::string* error) { return Glassier::Platform::ChooseFolder(error); }, [desk](const fs::path& folder) { desk.actions->open(folder); });
}

void SaveDocumentAs(const Desk& desk, std::function<void()> then) {
    const std::string name = desk.editor->Name() + (desk.editor->file.empty() ? "" : " copy") + ".icon";
    Choose(desk, [name](std::string* error) { return Glassier::Platform::ChooseFileToSave(name, kDocument, error); }, [desk, then = std::move(then)](const fs::path& file) {
        std::string error;
        if (!desk.editor->SaveAs(file, &error)) return Fail(*desk.editor, error);
        desk.actions->named();
        if (then) then();
    });
}

void SaveDocument(const Desk& desk, std::function<void()> then) {
    if (desk.editor->file.empty()) return SaveDocumentAs(desk, std::move(then));
    std::string error;
    if (!desk.editor->Save(&error)) Fail(*desk.editor, error);
    else if (then) then();
}

void ExportPictures(const Desk& desk, std::vector<ExportPicture> pictures) {
    if (pictures.empty()) return;
    const bool one = pictures.size() == 1;
    const auto ask = [one, name = pictures.front().file](std::string* error) { return one ? Glassier::Platform::ChooseFileToSave(name, kPng, error) : Glassier::Platform::ChooseFolder(error); };
    Choose(desk, ask, [desk, one, pictures = std::move(pictures)](const fs::path& chosen) {
        desk.editor->exported = 0, desk.editor->exporting = static_cast<int>(pictures.size());
        desk.editor->Tell();
        std::thread([desk, one, pictures, chosen, document = desk.editor->Document(), name = desk.editor->Name()] {
            std::string error;
            fs::path folder = chosen / PathOf(name + " Exports");
            std::error_code failed;
            if (!one) {
                // Nothing that is there is written over.
                for (int number = 2; fs::exists(folder, failed); ++number) folder = chosen / PathOf(name + " Exports " + std::to_string(number));
                if (!fs::create_directories(folder, failed)) error = "Could not make the folder: " + failed.message();
            }
            IconDrawer drawer;
            for (std::size_t i = 0; i < pictures.size() && error.empty(); ++i) {
                WritePicture(drawer, document, pictures[i], one ? chosen : folder / PathOf(pictures[i].file), &error);
                desk.actions->perform([desk, i] { desk.editor->exported = static_cast<int>(i) + 1, desk.editor->Tell(); });
            }
            desk.actions->perform([desk, error] {
                desk.editor->exporting = 0, desk.editor->asking = Question::None;
                if (!error.empty()) Fail(*desk.editor, error);
                else desk.editor->Tell();
            });
        }).detach();
    });
}

void CopyIconAsImage(const Desk& desk) {
    const Viewer& viewer = desk.editor->viewer;
    DrawApart(desk, desk.editor->Document(), AskFor(*desk.editor, viewer.platform, viewer.rendition, PreviewPoints(viewer), viewer.previewSize > 0.0 ? viewer.previewScale : 1.0),
              [](const IconPicture& picture) { Glassier::Platform::SetClipboardImage(*ToImage(picture)); });
}

void CopyLayerImage(const Desk& desk) {
    const std::vector<const Member*> members = desk.editor->Selected();
    if (members.size() != 1 || !desk.editor->IsLayer(members.front()->id)) return;
    const std::string name = Resolve<std::string>(*members.front(), "image-name", desk.editor->Shown()).value_or(std::string());
    const auto held = desk.editor->Document().assets.find(name);
    if (held == desk.editor->Document().assets.end()) return;
    Asked asked;
    asked.side = 1024, asked.mode = RenderMode::Disabled;
    DrawApart(desk, AssetAlone(name, held->second), asked, [](const IconPicture& picture) { Glassier::Platform::SetClipboardImage(*ToImage(picture)); });
}

namespace {

class Program {
public:
    Program(const fs::path& assets, App::ProgramOptions options) : assets_(assets), gate_(std::make_shared<Gate>()), application_(assets, std::move(options)) { gate_->application = &application_; }
    ~Program() {
        const std::lock_guard lock(gate_->mutex);
        gate_->application = nullptr;
    }

    bool New(std::string* error) { return Show(IconDocument::New(), {}, error); }

    bool Open(const fs::path& file, std::string* error) {
        // A file that is open comes to the front.
        std::error_code none;
        for (const std::shared_ptr<Window>& window : windows_)
            if (window->host != nullptr && !window->desk.editor->file.empty() && fs::equivalent(window->desk.editor->file, file, none)) return window->host->Restore(), true;
        std::optional<IconDocument> document = IconDocument::Open(file, error);
        if (!document) return false;
        // An untouched new document gives its window.
        for (const std::shared_ptr<Window>& window : windows_) {
            Editor& editor = *window->desk.editor;
            if (window->host == nullptr || !editor.file.empty() || editor.history.Edited() || editor.history.CanUndo()) continue;
            editor.Replace(std::move(*document), file);
            window->desk.actions->named();
            return window->host->Restore(), true;
        }
        return Show(std::move(*document), file, error);
    }

    int Run() { return application_.Run(); }

private:
    struct Window {
        Desk desk;
        Glassier::Platform::WindowHost* host = nullptr;
    };
    // What a thread that is still at work when the program ends reaches nothing through.
    struct Gate {
        std::mutex mutex;
        App::Application* application = nullptr;
    };

    bool Show(IconDocument document, const fs::path& file, std::string* error) {
        const auto window = std::make_shared<Window>();
        const std::weak_ptr<Window> weak = window;
        window->desk = MakeDesk(std::move(document), file, assets_);
        const auto actions = std::make_shared<Actions>();
        actions->perform = [gate = gate_](std::function<void()> work) {
            const std::lock_guard lock(gate->mutex);
            if (gate->application != nullptr) gate->application->Perform(std::move(work));
        };
        const auto ask = [weak, perform = actions->perform](void (Glassier::Platform::WindowHost::*what)()) {
            return [weak, perform, what] {
                perform([weak, what] {
                    if (const std::shared_ptr<Window> there = weak.lock(); there && there->host != nullptr) (there->host->*what)();
                });
            };
        };
        const auto tell = [weak](std::string why) {
            if (const std::shared_ptr<Window> there = weak.lock()) Fail(*there->desk.editor, std::move(why));
        };
        actions->create = [this, tell] {
            if (std::string why; !New(&why)) tell(why);
        };
        actions->open = [this, tell](const fs::path& path) {
            if (std::string why; !Open(path, &why)) tell(why);
        };
        actions->close = ask(&Glassier::Platform::WindowHost::RequestClose);
        actions->closeNow = ask(&Glassier::Platform::WindowHost::Close);
        actions->named = [weak] {
            if (const std::shared_ptr<Window> there = weak.lock(); there && there->host != nullptr) there->host->SetTitle(there->desk.editor->Name());
        };
        actions->quit = [this] {
            for (const std::shared_ptr<Window>& each : windows_)
                if (each->host != nullptr) each->host->RequestClose();
        };
        window->desk.actions = actions;

        App::WindowOptions options = EditorWindowOptions();
        options.hosted = [weak](Glassier::Platform::WindowHost* host) {
            if (const std::shared_ptr<Window> there = weak.lock()) there->host = host;
        };
        options.shouldClose = [editor = window->desk.editor] {
            if (!editor->history.Edited()) return true;
            editor->asking = Question::Unsaved;
            return editor->Tell(), false;
        };
        options.closed = [this, weak] {
            Settings::Get().Keep();   // the strip's width, which no choice keeps
            application_.Perform([this, weak] { std::erase(windows_, weak.lock()); });
        };
        std::optional<App::WindowContent> content = PrepareEditor(window->desk, assets_, options, error);
        Glassier::Platform::WindowHost* const before = windows_.empty() ? nullptr : windows_.back()->host;
        windows_.push_back(window);
        if (!content || !application_.Open(std::move(options), std::move(*content), error)) return windows_.pop_back(), false;
        actions->named();
        // Under the title bar of the last one.
        if (before != nullptr && window->host != nullptr) window->host->PlaceBeside(*before, kTitleBar);
        return true;
    }

    fs::path assets_;
    std::vector<std::shared_ptr<Window>> windows_;
    std::shared_ptr<Gate> gate_;
    App::Application application_;   // the last: its windows go before what they show
};

} // namespace

int RunProgram(int argc, char** argv) {
    constexpr const char* kName = "Icon Composer";
    const App::Arguments arguments(argc, argv);
    arguments.UseLanguage();
    std::string error;
    const fs::path assets = App::ReadyAssets(kName, App::FindAssets(), &error);
    if (assets.empty()) return App::ReportFailure(kName, error.empty() ? "Assets was not found above the program or the working directory, nor named by GLASSIER_ASSETS." : error), 2;
    App::UseSystemText(assets);
    Program program(assets, {.program = kName});
    bool opened = false;
    for (int i = 1; i < argc; ++i) {
        if (!std::string_view(argv[i]).ends_with(".icon")) continue;
        if (program.Open(argv[i], &error)) opened = true;
        else App::ReportFailure(kName, error);
    }
    if (!opened && !program.New(&error)) return App::ReportFailure(kName, error), 1;
    return program.Run();
}

} // namespace IconComposer
