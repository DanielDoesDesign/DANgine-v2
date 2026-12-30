#include "ui/panels/building_menu/building_menu.h"

#include "buildings/actions.h"
#include "buildings/power.h"
#include "agents/movement/move_actions.h"
#include "buildings/building.h"
#include "buildings/upgradable.h"
#include "items/inventory.h"
#include "ui/overlays/overlay_zoom.h"
#include "ui/ui_tuning.h"

#include <dangine/combat/damage.h>
#include <dangine/components.h>
#include <dangine/console.h>
#include <dangine/core_systems.h>
#include <dangine/cvar.h>
#include <dangine/data_tables.h>
#include <dangine/devtools.h>
#include <dangine/input.h>
#include <dangine/log.h>

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/StringUtilities.h>

#include <cmath>
#include <format>
#include <limits>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
// building_menu_radius, building_menu_lift and building_menu_font: the ui_tuning table (ui/ui_tuning.h).
// The font is #menu's size at zoom 0 (building_menu.rcss sizes are em of it).
CVar* g_sharp = nullptr;

class BuildingMenuMediator final : public ui::Mediator {
public:
    explicit BuildingMenuMediator(BuildingMenus& menus, Scene& scene) : menus_(menus), scene_(scene) {}

    void onOpen() override { builtFor_ = kNoEntity; } // a (re)loaded document: fill it again

    void onEvent(const ui::Event& e) override {
        if (e.type != ui::Event::Type::Clicked || !e.id.starts_with("act_")) return;
        menus_.press(std::atoi(e.id.c_str() + 4));
    }

    void onFrame() override {
        Rml::Element* menu = element("menu");
        if (!menu) return;
        const EntityId target = menus_.target();
        if (target != builtFor_) build(target);
        const int n = static_cast<int>(menus_.buttons().size());
        for (int i = 0; i < n; ++i) { // labels and states change with the coins, the level, the health
            Rml::Element* b = element(std::format("act_{}", i));
            if (!b) continue;
            const std::string text = menus_.buttonText(scene_, i);
            if (b->GetInnerRML() != Rml::StringUtilities::EncodeRml(text)) b->SetInnerRML(Rml::StringUtilities::EncodeRml(text));
            const bool enabled = menus_.buttonEnabled(scene_, i);
            if (enabled == b->HasAttribute("disabled")) enabled ? b->RemoveAttribute("disabled") : b->SetAttribute("disabled", "");
        }
        const BuildingMenus::Place& p = menus_.place();
        if (!p.shown) return void(menu->SetProperty("visibility", "hidden"));
        menu->SetProperty("visibility", "visible");
        // Its size with the world (its rcss sizes are em of this font-size), then its bottom centre on the
        // building's top. (The UI renderer has no RCSS transforms: the scale is laid out, not drawn.)
        menu->SetProperty("font-size", std::format("{:.3f}dp", uiTuning("building_menu_font", 6.0f) * p.scale));
        const float dp = document() && document()->GetContext() ? document()->GetContext()->GetDensityIndependentPixelRatio() : 1.0f;
        const Rml::Vector2f size = menu->GetBox().GetSize(Rml::BoxArea::Border) / std::max(dp, 0.01f);
        menu->SetProperty("left", std::format("{:.2f}dp", p.at.x - size.x * 0.5f));
        menu->SetProperty("top", std::format("{:.2f}dp", p.at.y - size.y));
        menu->SetProperty("opacity", std::format("{:.3f}", p.fade));
        int focus = -1;
        if (const Rml::Element* f = document() && document()->GetContext() ? document()->GetContext()->GetFocusElement() : nullptr; f && f->GetId().starts_with("act_"))
            focus = std::atoi(f->GetId().c_str() + 4);
        menus_.focus = focus;
    }

private:
    void build(EntityId target) {
        builtFor_ = target;
        const Building* b = scene_.registry.get<Building>(target);
        setText("title", b ? buildingTitle(b->kind) : "");
        std::string rml;
        for (std::size_t i = 0; i < menus_.buttons().size(); ++i)
            rml += std::format("<button id=\"act_{}\" class=\"btn\">{}</button>", i, Rml::StringUtilities::EncodeRml(menus_.buttons()[i].label));
        if (Rml::Element* box = element("buttons")) box->SetInnerRML(rml);
        if (Rml::Element* first = element("act_0")) first->Focus(); // a new building: from the top
    }

    BuildingMenus& menus_;
    Scene& scene_;
    EntityId builtFor_ = kNoEntity;
};
} // namespace

void BuildingMenus::init(Scene& scene) {
    scene_ = &scene;
    g_sharp = cvars().add("sf_building_menu_sharp", "0", "Squadfare: the building quick menus' text at the window's resolution (0: at world texels)");
    panels_.define("building_menu", [this] { return std::make_unique<BuildingMenuMediator>(*this, *scene_); }); // assets/ui/panels/building_menu.rml
    watch("sf_bmenu_open", [this] { return target_ == kNoEntity ? -1.0 : static_cast<double>(target_); }, "Squadfare: the building whose quick menu is open (-1 none)");
    watch("sf_bmenu_buttons", [this] { return static_cast<double>(buttons_.size()); }, "Squadfare: buttons on the open building menu");
    watch("sf_bmenu_focus", [this] { return static_cast<double>(focus); }, "Squadfare: the building menu's focused button (-1 none)");
    watch("sf_bmenu_scale", [this] { return static_cast<double>(place_.scale); }, "Squadfare: the open building menu's scale with the world (1 at zoom 0, as the health bars)");
    watch("sf_bmenu_fade", [this] { return static_cast<double>(place_.fade); }, "Squadfare: the open building menu's opacity (zoomed far out: fading)");
    watch("sf_bmenu_presses", [this] { return static_cast<double>(presses_); }, "Squadfare: building menu buttons pressed (that did something)");
    console().addCommand("sf_bmenu_press", "sf_bmenu_press <i>: presses button i of the open building menu, as Interact on it", [this](const Console::Args& a, std::string& out) {
        if (a.size() < 2 || target_ == kNoEntity) return void(out += "usage: sf_bmenu_press <i> (a building menu open)\n");
        const int before = presses_;
        press(std::atoi(a[1].c_str()));
        out += presses_ > before ? "pressed\n" : "nothing happened (disabled, or no such button)\n";
    });
}

void BuildingMenus::update(Scene& scene, bool allowed) {
    Registry& reg = scene.registry;
    const Transform* pt = reg.get<Transform>(scene.playerEntity);
    const DataTable* table = dataTable("building_menus");
    EntityId best = kNoEntity;
    if (allowed && pt && table) {
        float bestGap = std::numeric_limits<float>::max();
        const float radius = uiTuning("building_menu_radius", 1.5f);
        reg.each<Building, Transform>([&](EntityId e, Building& b, Transform& t) {
            if (const cb::Health* h = reg.get<cb::Health>(e); h && h->dead) return;
            bool hasMenu = false;
            for (int r = 0; r < table->rowCount() && !hasMenu; ++r) hasMenu = table->getString(r, "kind") == b.kind;
            if (!hasMenu) return; // no menu for its kind
            const float dx = t.position.x - pt->position.x, dz = t.position.z - pt->position.z;
            const float gap = std::max(0.0f, std::sqrt(dx * dx + dz * dz) - std::max(b.size.x, b.size.z) * 0.5f); // from its box's side
            if (gap <= radius && gap < bestGap) bestGap = gap, best = e;
        });
    }
    if (best != target_) {
        target_ = best;
        buttons_.clear();
        focus = -1;
        if (const Building* b = reg.get<Building>(target_); b && table)
            for (int r = 0; r < table->rowCount(); ++r)
                if (table->getString(r, "kind") == b->kind)
                    buttons_.push_back({table->getString(r, "label"), table->getString(r, "action"), table->getInt(r, "cost")});
        if (target_ != kNoEntity && !panels_.isOpen("building_menu")) panels_.open("building_menu");
        if (target_ == kNoEntity) panels_.closeAll();
        up_ = down_ = accept_ = false;
    }
    if (target_ == kNoEntity) return;
    if (const PlayerInput* in = localIntent(scene)) { // the menu has these keys while open
        static const PlayerAction menuUp = playerAction("menu_up"), menuDown = playerAction("menu_down");
        up_ = up_ || in->hit(menuUp);
        down_ = down_ || in->hit(menuDown);
        accept_ = accept_ || in->hit(moveActions().interact);
    }
}

void BuildingMenus::frame(const Canvas2D& overlays, glm::vec2 canvas, Scene& scene, const pixelcam::PixelCamera& camera) {
    place_ = {};
    if (const Transform* t = scene.registry.get<Transform>(target_)) {
        const Building* b = scene.registry.get<Building>(target_);
        const glm::vec3 top = shownTransform(scene.registry, target_, *t).position + glm::vec3(0.0f, (b ? b->size.y : 1.0f) + uiTuning("building_menu_lift", 0.15f), 0.0f);
        const pixelcam::ScreenAnchor a = overlayAnchor(camera, top);
        place_ = {a.at, overlayZoomScale(camera, a), overlayFade(camera), a.inFront && overlayFade(camera) > 0.0f}; // as the health bars
    }
    panels_.setHighResolution(g_sharp && g_sharp->asBool());
    ui::FrameInput f;
    Input& in = input();
    const glm::vec2 ui = overlays.renderer().uiSize(), at = in.pointer(); // the pointer is in pixel 2d's UI pixels
    if (at.x >= 0.0f && ui.x > 0.0f && ui.y > 0.0f) f.pointer = at / ui * canvas;
    f.pointerDown = in.pointerDown(0);
    f.clicked = in.pointerClicked();
    f.up = up_, f.down = down_, f.accept = accept_ && place_.shown; // the tick's keys, once
    up_ = down_ = accept_ = false;
    panels_.frame(overlays, canvas, f);
}

std::string BuildingMenus::buttonText(const Scene& scene, int index) const {
    if (index < 0 || index >= static_cast<int>(buttons_.size())) return {};
    const BuildingMenuButton& b = buttons_[static_cast<std::size_t>(index)];
    std::string text = b.label;
    if (b.action == "upgrade")
        if (const Upgradable* u = scene.registry.get<Upgradable>(target_))
            text += u->level >= u->maxLevel ? "  max" : std::format("  {}/{}", u->level + 1, u->maxLevel);
    if (b.cost > 0) text += std::format("  {}c", b.cost);
    if (b.action != "repair" && !powered(scene, target_)) text += "  low power"; // buildings/power.h
    return text;
}

bool BuildingMenus::buttonEnabled(const Scene& scene, int index) const {
    if (index < 0 || index >= static_cast<int>(buttons_.size()) || target_ == kNoEntity) return false;
    const BuildingMenuButton& b = buttons_[static_cast<std::size_t>(index)];
    if (b.action != "upgrade" && b.action != "repair") return true; // the game's own (onAction)
    return whyNotUse(scene, scene.playerEntity, target_, b.action).empty(); // the player acts as any agent does (actions.h)
}

void BuildingMenus::press(int index) {
    if (!scene_ || !buttonEnabled(*scene_, index)) return;
    const BuildingMenuButton& b = buttons_[static_cast<std::size_t>(index)];
    Scene& scene = *scene_;
    if (b.action == "upgrade" || b.action == "repair") {
        if (!use(scene, scene.playerEntity, target_, b.action)) return; // its rules, coins and effect: actions.h
    } else if (onAction) {
        onAction(scene, target_, b.action);
        if (b.cost > 0)
            if (Inventory* inv = scene.registry.get<Inventory>(scene.playerEntity)) inv->consume("coin", b.cost);
    }
    ++presses_;
    log::info("building menu: {} on {}", b.action, target_);
}

} // namespace squadfare
