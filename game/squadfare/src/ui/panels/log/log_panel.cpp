#include "ui/panels/log/log_panel.h"

#include <dangine/cvar.h>
#include <dangine/log.h>

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/StringUtilities.h>

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <format>
#include <string>
#include <vector>

namespace squadfare {

using namespace dangine;
using namespace dangine::ui;

namespace {

const char* levelClass(log::Level l) {
    switch (l) {
    case log::Level::Debug: return "debug";
    case log::Level::Warn: return "warning";
    case log::Level::Error: return "error";
    default: return "info";
    }
}

// G_Logger's write_log: "[%s] [%s] %s" % [the system time, category.to_upper(), message].
std::string lineText(const log::Entry& e) {
    std::string category = e.category;
    std::transform(category.begin(), category.end(), category.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return std::format("[{:02}:{:02}:{:02}] [{}] {}", e.clock / 3600, e.clock / 60 % 60, e.clock % 60, category, e.text);
}

class LogMediator final : public Mediator {
public:
    LogMediator() : lines_(cvars().find("log_hud_lines")) {}

    void onOpen() override { shownSeq_ = ~std::uint64_t(0); } // a (re)loaded document: fill it again

    void onEvent(const Event&) override {}

    void onFrame() override {
        const int n = std::max(1, lines_ ? lines_->asInt() : 5);
        const std::uint64_t seq = log::outputEnabled(log::Output::Hud) ? log::hudSeq() : 0;
        if (seq == shownSeq_ && n == shownLines_) return; // nothing new: the document is not laid out again
        shownSeq_ = seq, shownLines_ = n;
        Rml::Element* box = element("log");
        if (!box) return;
        if (seq == 0) return void(box->SetProperty("display", "none"));
        const std::vector<log::Entry> all = log::hudEntries();
        std::string rml;
        for (std::size_t i = all.size() - std::min(all.size(), static_cast<std::size_t>(n)); i < all.size(); ++i)
            rml += std::format("<div class=\"line {}\">{}</div>", levelClass(all[i].level), Rml::StringUtilities::EncodeRml(lineText(all[i])));
        box->SetInnerRML(rml);
        box->RemoveProperty("display");
    }

private:
    const CVar* lines_;
    std::uint64_t shownSeq_ = ~std::uint64_t(0);
    int shownLines_ = 0;
};

} // namespace

std::unique_ptr<Mediator> logMediator() { return std::make_unique<LogMediator>(); }

} // namespace squadfare
