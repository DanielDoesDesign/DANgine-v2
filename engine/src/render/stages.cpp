// The frame's stages (stages.h): the built-in list, A and B open to addition, C and D fixed.
#include <dangine/render/stages.h>

#include <dangine/console.h>
#include <dangine/guard.h>
#include <dangine/log.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <format>
#include <mutex>
#include <set>

namespace dangine::render {
namespace {

constexpr log::Channel kRenderLog{"render"};

bool openGroup(Group g) { return g == Group::SubViewport || g == Group::Viewport; }

// Hidden stages by id (setStageShown): read on every draw, so a flat array, no lock. Ids past it are
// always shown (a game adds a handful of stages; ids are not reused).
std::array<std::atomic<bool>, 256> g_hidden{};

struct Registry {
    std::mutex mutex;
    std::set<std::string, std::less<>> names; // interned, never erased: zone names stay valid
    std::vector<Stage> list;
    StageId next = 1;

    const char* intern(std::string_view s) {
        auto it = names.find(s);
        if (it == names.end()) it = names.emplace(s).first;
        return it->c_str();
    }
    void builtIn(Group g, int order, const char* name) {
        Stage s;
        s.id = next++, s.group = g, s.order = order, s.name = intern(name), s.owner = "engine", s.builtIn = true;
        list.push_back(std::move(s));
    }
    Registry() {
        builtIn(Group::SubViewport, 10, stage::kSky);
        builtIn(Group::SubViewport, 20, stage::kWorld);
        builtIn(Group::SubViewport, 30, stage::kSprites);
        builtIn(Group::SubViewport, 40, stage::kPixel2d);
        builtIn(Group::Viewport, 10, stage::kPicture);
        builtIn(Group::Viewport, 20, stage::kSmoothSprites);
        builtIn(Group::Viewport, 28, stage::kOverlays);
        builtIn(Group::Viewport, 30, stage::kHud);
        int order = 10;
        for (const char* n : stage::kDebugStages) builtIn(Group::Debug, order, n), order += 10;
        order = 10;
        for (const char* n : stage::kEditorStages) builtIn(Group::Editor, order, n), order += 10;
    }
    Stage* find(StageId id) {
        auto it = std::find_if(list.begin(), list.end(), [&](const Stage& s) { return s.id == id; });
        return it == list.end() ? nullptr : &*it;
    }
};

Registry& registry() {
    static Registry r;
    return r;
}

} // namespace

char groupLetter(Group g) { return static_cast<char>('A' + static_cast<int>(g)); }

const char* groupName(Group g) {
    switch (g) {
    case Group::SubViewport: return "sub-viewport";
    case Group::Viewport: return "viewport";
    case Group::Debug: return "debug";
    case Group::Editor: return "editor";
    }
    return "?";
}

StageId addStage(Group group, std::string_view name, int order, std::string_view owner) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    const bool fixed = !openGroup(group);
    DANGINE_ASSERT(!fixed,
                  "stage '{}' (by {}): {} {} is fixed and cannot be added to; draw with its stages (dev_stages.h), "
                  "or ask the user (docs/design/RENDER_PIPELINE.md)",
                  name, owner, groupLetter(group), groupName(group));
    if (fixed) return 0;
    DANGINE_ASSERT(!name.empty(), "a stage without a name (by {}): name it, it names its profiler zone", owner);
    if (name.empty()) return 0;
    const bool nameTaken = std::any_of(r.list.begin(), r.list.end(), [&](const Stage& s) { return name == s.name; });
    DANGINE_ASSERT(!nameTaken, "stage '{}' (by {}): the name is taken; stage names are unique (r_stages lists them)", name, owner);
    if (nameTaken) return 0;
    const auto clash = std::find_if(r.list.begin(), r.list.end(), [&](const Stage& s) { return s.group == group && s.order == order; });
    DANGINE_ASSERT(clash == r.list.end(), "stage '{}' (by {}): order {} in {} is taken by '{}'; pick a free order (r_stages)", name, owner,
                  order, groupName(group), clash == r.list.end() ? "" : clash->name);
    if (clash != r.list.end()) return 0;
    Stage s;
    s.id = r.next++, s.group = group, s.order = order, s.name = r.intern(name), s.owner = std::string(owner);
    kRenderLog.info("stage added: {} {} '{}', order {}, by {}", groupLetter(group), groupName(group), name, order, owner);
    r.list.push_back(std::move(s));
    return r.list.back().id;
}

bool removeStage(StageId id) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    const Stage* s = r.find(id);
    DANGINE_ASSERT(s != nullptr, "removeStage({}): no such stage", id);
    if (!s) return false;
    DANGINE_ASSERT(!s->builtIn, "stage '{}' is built in: it changes with the render pipeline plan's steps, not at run time "
                               "(docs/design/RENDER_PIPELINE.md)", s->name);
    if (s->builtIn) return false;
    kRenderLog.info("stage removed: {} {} '{}' (by {})", groupLetter(s->group), groupName(s->group), s->name, s->owner);
    if (id < g_hidden.size()) g_hidden[id].store(false, std::memory_order_relaxed);
    std::erase_if(r.list, [&](const Stage& x) { return x.id == id; });
    return true;
}

std::vector<Stage> stages() {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    std::vector<Stage> out = r.list;
    std::stable_sort(out.begin(), out.end(), [](const Stage& a, const Stage& b) {
        return a.group != b.group ? a.group < b.group : a.order < b.order;
    });
    return out;
}

StageId findStage(std::string_view name) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    const auto it = std::find_if(r.list.begin(), r.list.end(), [&](const Stage& s) { return name == s.name; });
    return it == r.list.end() ? 0 : it->id;
}

bool setStageShown(StageId id, bool shown) {
    {
        Registry& r = registry();
        std::lock_guard lock(r.mutex);
        if (!r.find(id)) return false;
    }
    if (id >= g_hidden.size()) return shown; // past the array: always shown
    g_hidden[id].store(!shown, std::memory_order_relaxed);
    return true;
}

bool stageShown(StageId id) { return id >= g_hidden.size() || !g_hidden[id].load(std::memory_order_relaxed); }

const char* stageName(StageId id) {
    Registry& r = registry();
    std::lock_guard lock(r.mutex);
    const Stage* s = r.find(id);
    return s ? s->name : "";
}

void registerStageCommands() {
    console().addCommand("r_stages",
                         "list the frame's stages, bottom to top: A sub-viewport and B viewport (the game, open), "
                         "C debug and D editor (development, fixed)",
                         [](const Console::Args&, std::string& out) {
                             const std::vector<Stage> list = stages();
                             bool first = true;
                             for (std::size_t i = 0; i < list.size(); ++i) {
                                 const Stage& s = list[i];
                                 if (i == 0 || list[i - 1].group != s.group) {
                                     const bool open = openGroup(s.group);
                                     out += std::format("{}{} {} ({}, {})\n", first ? "" : "\n", groupLetter(s.group), groupName(s.group),
                                                        open ? "the game" : "development", open ? "open" : "fixed");
                                     first = false;
                                 }
                                 out += std::format("  {:>3}  {:<16} {}\n", s.order, s.name, s.builtIn ? s.owner : s.owner + " (added)");
                                 if (!stageShown(s.id)) out.insert(out.size() - 1, "  (hidden)");
                             }
                         });
}

} // namespace dangine::render
