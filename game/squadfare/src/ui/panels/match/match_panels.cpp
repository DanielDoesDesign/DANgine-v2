#include "ui/panels/match/match_panels.h"

#include "game_types/game_type.h"

#include <dangine/cvar.h>

#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/StringUtilities.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <format>
#include <map>
#include <span>
#include <vector>

namespace squadfare {

using namespace dangine;

namespace {

// Writes to the document only when a value changed (a new text or style lays it out again).
class CachedMediator : public ui::Mediator {
public:
    void onOpen() override { shown_.clear(); } // a (re)loaded document: write everything again

protected:
    void text(const std::string& id, const std::string& value) {
        if (changed(id, value)) setText(id, value);
    }
    void show(const std::string& id, bool on) {
        if (Rml::Element* e = element(id); e && changed(id + ":shown", on ? "1" : "0")) {
            if (on) e->RemoveProperty("display");
            else e->SetProperty("display", "none");
        }
    }
    void forget(const std::string& id) { shown_.erase(id); } // its element was replaced
    void klass(const std::string& id, const std::string& name, bool on) {
        if (Rml::Element* e = element(id); e && changed(id + ":" + name, on ? "1" : "0")) e->SetClass(name, on);
    }

private:
    bool changed(const std::string& key, const std::string& value) {
        auto [it, added] = shown_.try_emplace(key, value);
        if (added) return true;
        if (it->second == value) return false;
        it->second = value;
        return true;
    }
    std::map<std::string, std::string> shown_;
};

// A game mode's own option on the pre-game panel: a cvar stepped with - and +, shown as value * shown.
struct ModeOption {
    const char* cvar;
    const char* label;
    float step, min, max;
    float shown = 1.0f; // the value as shown (seconds as minutes: 1 / 60)
    const char* unit = "";
};
constexpr ModeOption kLength{"sf_match_length", "Match length", 60.0f, 60.0f, 3600.0f, 1.0f / 60.0f, " min"};
constexpr ModeOption kWarOptions[] = {kLength};
constexpr ModeOption kCtfOptions[] = {kLength, {"sf_ctf_captures", "Captures to win", 1.0f, 1.0f, 10.0f},
                                      {"sf_ctf_return", "Flag return", 5.0f, 5.0f, 60.0f, 1.0f, " s"}};

struct ModeInfo {
    const char* name;
    const char* welcome;
    std::span<const ModeOption> options;
};
ModeInfo modeInfo(GameTypeId type) {
    if (type == GameTypeId::Ctf)
        return {"Capture the Flag",
                "Take the enemy flag from their stand and bring it to yours while your own flag is home. A dropped flag goes home "
                "when a defender touches it, or after a while. Most captures wins.",
                kCtfOptions};
    return {"Tower Defense", // TowerDGame's game_type_name
            "Welcome to WAR mode, this game mode means you build your base up and develop defences. You gather resources, and "
            "upgrade as you go. You eventually will have enough momentum to overpower the enemy. KEEP IT UP!",
            kWarOptions};
}

class PreGameMediator final : public CachedMediator {
public:
    explicit PreGameMediator(MatchPanels& p) : p_(p) {}
    void onOpen() override {
        CachedMediator::onOpen();
        builtFor_ = -1;
    }
    void onEvent(const ui::Event& e) override {
        if (e.type != ui::Event::Type::Clicked || !p_.match || p_.match->state() != MatchState::PreGame) return;
        if (e.id == "ready") p_.ready = true;
        const bool dec = e.id.starts_with("opt_dec_"), inc = e.id.starts_with("opt_inc_");
        if (!dec && !inc) return;
        const std::span<const ModeOption> opts = modeInfo(currentGameType()).options;
        const std::size_t i = static_cast<std::size_t>(std::atoi(e.id.c_str() + 8));
        if (i >= opts.size()) return;
        const ModeOption& o = opts[i];
        const CVar* v = cvars().find(o.cvar);
        const float value = std::clamp((v ? v->asFloat() : o.min) + (inc ? o.step : -o.step), o.min, o.max);
        cvars().set(o.cvar, std::format("{:g}", value));
    }
    void onFrame() override {
        if (!p_.match) return;
        const Match& m = *p_.match;
        show("panel", m.state() == MatchState::PreGame);
        text("map", p_.mapName);
        const GameTypeId type = currentGameType();
        const ModeInfo info = modeInfo(type);
        if (static_cast<int>(type) != builtFor_) build(info), builtFor_ = static_cast<int>(type);
        for (std::size_t i = 0; i < info.options.size(); ++i) {
            const ModeOption& o = info.options[i];
            const CVar* v = cvars().find(o.cvar);
            text(std::format("opt_val_{}", i), std::format("{:g}{}", (v ? v->asFloat() : 0.0f) * o.shown, o.unit));
        }
        // The countdown after READY, then GO for a second once it hits zero.
        const bool go = m.state() == MatchState::Running && m.time() < 1.0f;
        show("countdown", m.state() == MatchState::Countdown || go);
        text("countdown", go ? "GO!" : std::format("{}", std::max(1, static_cast<int>(std::ceil(m.countdown())))));
    }

private:
    // The mode's name, welcome text and option rows (label, -, value, +).
    void build(const ModeInfo& info) {
        text("type", info.name);
        text("welcome", info.welcome);
        std::string rml;
        for (std::size_t i = 0; i < info.options.size(); ++i)
            rml += std::format("<div class=\"option\"><span class=\"label\">{}</span><button id=\"opt_dec_{}\" class=\"step\">-</button>"
                               "<span id=\"opt_val_{}\" class=\"value\"></span><button id=\"opt_inc_{}\" class=\"step\">+</button></div>",
                               Rml::StringUtilities::EncodeRml(info.options[i].label), i, i, i);
        if (Rml::Element* box = element("mode_options")) box->SetInnerRML(rml);
        for (std::size_t i = 0; i < info.options.size(); ++i) forget(std::format("opt_val_{}", i)); // new elements: write their values
    }

    MatchPanels& p_;
    int builtFor_ = -1; // the game type the option rows are for
};

class PostGameMediator final : public CachedMediator {
public:
    explicit PostGameMediator(MatchPanels& p) : p_(p) {}
    void onEvent(const ui::Event& e) override {
        if (e.type != ui::Event::Type::Clicked || !p_.match || !p_.match->over()) return;
        if (e.id == "return") p_.choice = MatchPanels::Choice::Return;
        else if (e.id == "again") p_.choice = MatchPanels::Choice::PlayAgain;
    }
    void onFrame() override {
        if (!p_.match) return;
        const Match& m = *p_.match;
        show("screen", m.over());
        if (!m.over()) return;
        const MatchState s = m.state();
        text("result", s == MatchState::Won ? "VICTORY" : s == MatchState::Lost ? "DEFEAT" : "DRAW");
        klass("result", "won", s == MatchState::Won);
        klass("result", "lost", s == MatchState::Lost);
        text("time", "Time: " + clockText(m.time()));
    }

private:
    MatchPanels& p_;
};

} // namespace

std::unique_ptr<ui::Mediator> preGameMediator(MatchPanels& panels) { return std::make_unique<PreGameMediator>(panels); }
std::unique_ptr<ui::Mediator> postGameMediator(MatchPanels& panels) { return std::make_unique<PostGameMediator>(panels); }

} // namespace squadfare
