#include "ui/panels/build_menu/build_menu.h"

#include "buildings/building.h"
#include "buildings/economy.h"
#include "buildings/placement.h"
#include "common/team.h"

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/StringUtilities.h>

#include <cstdlib>
#include <format>
#include <string>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {

class BuildMenuMediator final : public ui::Mediator {
public:
    BuildMenuMediator(Placement& placement, Scene& scene) : placement_(placement), scene_(scene) {}

    void onOpen() override { kinds_.clear(); } // a (re)loaded document: fill it again

    void onEvent(const ui::Event& e) override {
        if (e.type != ui::Event::Type::Clicked || !e.id.starts_with("kind_")) return;
        const std::size_t i = static_cast<std::size_t>(std::atoi(e.id.c_str() + 5));
        if (i < kinds_.size()) placement_.choose(kinds_[i]);
    }

    void onFrame() override {
        Rml::Element* bar = element("bar");
        if (!bar) return;
        const bool shown = placement_.building();
        if (shown != shown_) bar->SetProperty("visibility", shown ? "visible" : "hidden"), shown_ = shown;
        if (!shown) return;
        if (const std::vector<std::string> kinds = buildableKinds(); kinds != kinds_) build(kinds); // the table changed
        const int gems = teamGems(kPlayerTeam);
        for (std::size_t i = 0; i < kinds_.size(); ++i) {
            Rml::Element* b = element(std::format("kind_{}", i));
            if (!b) continue;
            b->SetClass("selected", kinds_[i] == placement_.kind());
            const bool afford = gems >= buildingCost(kinds_[i]);
            if (afford == b->HasAttribute("disabled")) afford ? b->RemoveAttribute("disabled") : b->SetAttribute("disabled", "");
        }
    }

private:
    void build(const std::vector<std::string>& kinds) {
        kinds_ = kinds;
        std::string rml;
        for (std::size_t i = 0; i < kinds_.size(); ++i)
            rml += std::format("<button id=\"kind_{}\" class=\"kind\">{}<span class=\"cost\"><span class=\"gem\">&nbsp;</span>{}</span></button>", i,
                               Rml::StringUtilities::EncodeRml(buildingTitle(kinds_[i])), buildingCost(kinds_[i]));
        if (Rml::Element* box = element("kinds")) box->SetInnerRML(rml);
    }

    Placement& placement_;
    Scene& scene_;
    std::vector<std::string> kinds_;
    bool shown_ = true; // the document starts visible: hidden on the first frame
};

} // namespace

std::unique_ptr<ui::Mediator> buildMenuMediator(Placement& placement, Scene& scene) { return std::make_unique<BuildMenuMediator>(placement, scene); }

} // namespace squadfare
