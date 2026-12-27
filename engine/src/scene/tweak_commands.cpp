// Console commands and watches for the tweaks (tweaks.h): list, set, revert, clear, reload.
#include <dangine/scene_commands.h>

#include <dangine/console.h>
#include <dangine/devtools.h>
#include <dangine/reflect.h>
#include <dangine/scene.h>
#include <dangine/tweaks.h>

#include <format>
#include <string>

namespace dangine {

namespace {

std::string line(std::size_t i, const Tweak& t) {
    return std::format("{} {} = {}{}\n", i, t.key(), t.value.dump(), t.was.is_null() ? "" : " (was " + t.was.dump() + ")");
}

} // namespace

void tweakCommands(const SceneSource& src) {
    setTweaksScene(src); // table edits reach the linked fields of the scene running
    Console& c = console();
    c.addCommand("tweaks", "tweaks: the tweaks not baked yet (index, where, Component.field = value, was) and their file",
                 [](const Console::Args&, std::string& out) {
                     if (!kTweaksEnabled) return void(out += "tweaks are off in release builds\n");
                     out += std::format("{} tweak(s) in {}\n", tweaks().size(), tweaksPath().string());
                     for (std::size_t i = 0; i < tweaks().size(); ++i) out += line(i, tweaks()[i]);
                 });
    c.addCommand("tweak", "tweak kind|entity <entity> <Component.field> <value>: a tweak of that field for the entity's whole kind, "
                          "or for this placed entity only (value as JSON: 2.5, true, [1,0.5,0], \"text\"); applied live and kept",
                 [src](const Console::Args& a, std::string& out) {
                     Scene* s = src();
                     if (!s) return void(out += "no scene is running\n");
                     if (a.size() < 5 || (a[1] != "kind" && a[1] != "entity"))
                         return void(out += "usage: tweak kind|entity <entity> <Component.field> <value>\n");
                     const EntityId e = static_cast<EntityId>(std::stoul(a[2]));
                     const std::size_t dot = a[3].find('.');
                     if (!s->registry.alive(e) || dot == std::string::npos) return void(out += "no such entity, or not Component.field\n");
                     Tweak t;
                     const Tweak::Scope scope = a[1] == "kind" ? Tweak::Scope::Kind : Tweak::Scope::Entity;
                     if (!tweakFor(*s, e, scope, a[3].substr(0, dot), a[3].substr(dot + 1), t))
                         return void(out += std::format("cannot tweak {} of entity {} by {}\n", a[3], e, a[1]));
                     std::string text;
                     for (std::size_t i = 4; i < a.size(); ++i) text += (i > 4 ? " " : "") + a[i];
                     t.value = nlohmann::json::parse(text, nullptr, false);
                     if (t.value.is_discarded()) t.value = text;
                     t.was = nullptr;
                     if (t.scope == Tweak::Scope::Cell) { // a linked field: its table cell, as the field writes it
                         const TypeInfo* type = findType(a[3].substr(0, dot));
                         const FieldInfo* f = type ? type->field(a[3].substr(dot + 1)) : nullptr;
                         void* obj = f ? type->get(s->registry, e) : nullptr;
                         if (!obj) return void(out += "not on that entity\n");
                         const nlohmann::json old = fieldToJson(*f, obj);
                         if (!fieldFromJson(*f, obj, t.value)) return void(out += std::format("{} does not fit {}\n", t.value.dump(), a[3]));
                         t.value = fieldToText(*f, obj);
                         fieldFromJson(*f, obj, old);
                     }
                     std::string why;
                     out += setTweak(*s, t, &why) ? std::format("tweaked {} = {}\n", t.key(), t.value.dump()) : why + "\n";
                 });
    c.addCommand("tweak_revert", "tweak_revert <index>: forget one tweak (see tweaks); its old value goes back on the entities",
                 [src](const Console::Args& a, std::string& out) {
                     Scene* s = src();
                     if (!s) return void(out += "no scene is running\n");
                     const std::size_t i = a.size() > 1 ? std::stoul(a[1]) : tweaks().size();
                     if (i >= tweaks().size()) return void(out += "no such tweak (see tweaks)\n");
                     const std::string key = tweaks()[i].key();
                     revertTweak(*s, key);
                     out += "reverted " + key + "\n";
                 });
    c.addCommand("tweaks_clear", "tweaks_clear: forget every tweak (their old values go back on the entities)",
                 [src](const Console::Args&, std::string& out) {
                     Scene* s = src();
                     if (!s) return void(out += "no scene is running\n");
                     const std::size_t n = tweaks().size();
                     clearTweaks(*s);
                     out += std::format("cleared {} tweak(s)\n", n);
                 });
    c.addCommand("tweaks_reload", "tweaks_reload: read the tweaks file again and apply it to the live entities",
                 [src](const Console::Args&, std::string& out) {
                     reloadTweaks();
                     const int n = src() ? applyTweaks(*src()) : 0;
                     out += std::format("{} tweak(s), {} field(s) set\n", tweaks().size(), n);
                 });
    c.addCommand("tweaks_bake_list", "tweaks_bake_list: the kind tweaks, C++ defaults the editor cannot bake: each with where its default lives, for the LLM",
                 [](const Console::Args&, std::string& out) {
                     int n = 0;
                     for (const Tweak& t : tweaks()) {
                         if (t.scope != Tweak::Scope::Kind) continue;
                         ++n;
                         out += std::format("{} = {}{}\n  default: where the game builds a '{}' (its prefab or factory sets {}), else struct {}'s "
                                            "initialiser for {} (field {})\n",
                                            t.key(), t.value.dump(), t.was.is_null() ? "" : " (was " + t.was.dump() + ")", t.kind, t.component,
                                            t.component, t.field, t.field);
                     }
                     out += n ? std::format("{} kind tweak(s): change those defaults, then tweak_revert each\n", n) : "no kind tweaks\n";
                 });
    watch("tweak_count", [] { return static_cast<double>(tweaks().size()); }, "tweaks not baked yet (tweaks.h)");
}

} // namespace dangine
