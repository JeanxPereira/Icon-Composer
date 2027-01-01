#pragma once

// The pictures of the document the window shows, drawn on a thread of their own. Each is for a place of the window, which keeps its last
// picture until the next is there; of the pictures a place asks for while another is drawn only the newest is.

#include "Document/IconDocument.h"
#include "Drawing/IconPicture.h"
#include "Drawing/Outline.h"

#include <Glassier/Types.h>

#include <condition_variable>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace IconComposer {

// As the interface draws pictures: premultiplied floats.
std::shared_ptr<const Glassier::Image> ToImage(const IconPicture& picture);

// An asset's picture, null until it is there, and the side of its square in the asset's own units.
struct AssetArt {
    std::shared_ptr<const Glassier::Image> image;
    double side{};
};

class Pictures {
public:
    Pictures();
    ~Pictures();
    Pictures(const Pictures&) = delete;
    Pictures& operator=(const Pictures&) = delete;

    // The picture a place shows now; null while it has none. `version` names the document's state, and with `asked` the picture; the places are drawn
    // in the order of their names.
    std::shared_ptr<const Glassier::Image> Of(const std::string& place, const IconDocument& document, std::uint64_t version, const Asked& asked);
    // An asset by itself, a square of `side` pixels.
    std::shared_ptr<const Glassier::Image> OfAsset(const std::string& name, const Picture& bytes, int side);
    // And as large as it needs to be where it is drawn `shown` times its size.
    AssetArt ArtOfAsset(const std::string& name, const Picture& bytes, double shown);
    // The shape of an asset that is drawn `shown` times its size; null until there is one.
    std::shared_ptr<const Outline> OutlineOfAsset(const std::string& name, const Picture& bytes, double shown);
    // What could not be drawn of a place's last picture.
    std::string ErrorOf(const std::string& place) const;
    // Every picture asked for is there.
    bool Settled() const;

    void WhenReady(std::function<void()> told);   // told on the pictures' thread

private:
    struct Request {
        std::shared_ptr<const IconDocument> document;
        std::uint64_t version{};
        Asked asked;
        double outline = 0.0;   // the scale of the shape, where that is wanted and not the picture
    };
    struct Place {
        std::optional<Request> wanted;
        std::uint64_t version{};
        std::optional<Asked> asked;   // the last one asked for
        std::shared_ptr<const Glassier::Image> image;
        std::shared_ptr<const Outline> outline;
        std::string error;
    };
    Place Ask(const std::string& place, std::uint64_t version, const Asked& asked, const std::function<std::shared_ptr<const IconDocument>()>& document, double outline = 0.0);
    void Run();

    mutable std::mutex mutex_;
    std::condition_variable work_;
    std::map<std::string, Place> places_;
    std::shared_ptr<const IconDocument> document_;   // the one of `version_`, shared by the requests
    std::uint64_t version_{};
    std::function<void()> ready_;
    bool drawing_ = false, ending_ = false;
    std::thread thread_;
};

} // namespace IconComposer
