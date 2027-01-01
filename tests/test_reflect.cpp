// Opt-in reflection (reflect.h): names, values as JSON and text, data table rows, components.
#include <doctest/doctest.h>

#include <dangine/data_table.h>
#include <dangine/reflect.h>

#include <nlohmann/json.hpp>

using namespace dangine;

namespace {
enum class Mood : int { Calm, Angry };
struct Mob {
    float speedFactor = 1.0f;
    int hitPoints = 10;
    bool flies = false;
    glm::vec3 tint{1.0f};
    std::string name = "grunt";
    Mood mood = Mood::Calm;
};
struct Glow {
    float strength = 1.0f;
};
} // namespace

TEST_CASE("reflect: names, labels and a struct's fields") {
    CHECK(reflect::snakeCase("speedFactor") == "speed_factor");
    CHECK(reflect::snakeCase("hp") == "hp");
    CHECK(reflect::labelOf("speedFactor") == "Speed factor");
    const TypeInfo& t = DANGINE_REFLECT(Mob, DANGINE_FIELD(speedFactor, "Speed", 0.1f, 3.0f), DANGINE_FIELD(hitPoints), DANGINE_FIELD(flies),
                                        DANGINE_COLOUR(tint), DANGINE_FIELD(name), DANGINE_FIELD(mood));
    CHECK(typeOf<Mob>() == &t);
    CHECK(findType("Mob") == &t);
    REQUIRE(t.fields.size() == 6);
    CHECK(t.fields[0].label == "Speed");
    CHECK(t.fields[0].max == doctest::Approx(3.0f));
    CHECK(t.fields[1].name == "hit_points");
    CHECK(t.fields[3].type == FieldType::Colour3);
    CHECK(t.fields[5].type == FieldType::Int);
    CHECK_FALSE(t.component);

    Mob m;
    CHECK(fieldToJson(*t.field("speed_factor"), &m) == 1.0);
    CHECK(fieldFromJson(*t.field("tint"), &m, nlohmann::json::array({0.5, 0.25, 1.0})));
    CHECK(m.tint.y == doctest::Approx(0.25f));
    CHECK_FALSE(fieldFromJson(*t.field("tint"), &m, nlohmann::json::array({0.5})));
    CHECK(fieldFromJson(*t.field("mood"), &m, 1));
    CHECK(m.mood == Mood::Angry);
    CHECK(fieldToText(*t.field("tint"), &m) == "0.5;0.25;1");
    CHECK(fieldFromText(*t.field("flies"), &m, "yes"));
    CHECK(m.flies);
    CHECK_FALSE(fieldFromText(*t.field("hit_points"), &m, "lots"));
    CHECK(fieldFromText(*t.field("hit_points"), &m, "")); // empty: left as it was
    CHECK(m.hitPoints == 10);
}

TEST_CASE("reflect: an enum's values by name") {
    const TypeInfo& t = DANGINE_REFLECT(Mob, DANGINE_CHOICE(mood, "calm", "angry"));
    const FieldInfo& f = *t.field("mood");
    Mob m;
    CHECK(fieldFromJson(f, &m, "angry"));
    CHECK(m.mood == Mood::Angry);
    CHECK(fieldToJson(f, &m) == "angry");
    CHECK(fieldToText(f, &m) == "angry");
    CHECK_FALSE(fieldFromJson(f, &m, "sleepy"));
    CHECK(fieldFromText(f, &m, "calm"));
    CHECK(m.mood == Mood::Calm);
    CHECK(fieldFromJson(f, &m, 1)); // its number still reads
    CHECK(m.mood == Mood::Angry);
}

TEST_CASE("reflect: a data table row into a struct") {
    DANGINE_REFLECT(Mob, DANGINE_FIELD(speedFactor), DANGINE_FIELD(hitPoints), DANGINE_FIELD(flies), DANGINE_COLOUR(tint), DANGINE_FIELD(name));
    DataTable table;
    std::string error;
    REQUIRE(table.parse("id,speed_factor,hit_points,tint,unknown\nrunner,1.5,,1;0;0,x\n", error));
    Mob m;
    CHECK(readRow(table, table.findRow("runner"), m) == 2); // hit_points empty: the default stays
    CHECK(m.speedFactor == doctest::Approx(1.5f));
    CHECK(m.hitPoints == 10);
    CHECK(m.tint.x == doctest::Approx(1.0f));
    CHECK(m.tint.y == doctest::Approx(0.0f));
    CHECK(describe(*typeOf<Mob>(), &m).find("speed_factor = 1.5") != std::string::npos);
}

TEST_CASE("reflect: a component on an entity") {
    const TypeInfo& t = DANGINE_REFLECT_COMPONENT(Glow, DANGINE_FIELD(strength, "Strength", 0.0f, 5.0f));
    CHECK(t.component);
    bool listed = false;
    for (const TypeInfo* c : reflectedComponents()) listed = listed || c == &t;
    CHECK(listed);
    Registry reg;
    const EntityId e = reg.create();
    CHECK_FALSE(t.has(reg, e));
    CHECK(t.get(reg, e) == nullptr);
    reg.add<Glow>(e).strength = 2.0f;
    REQUIRE(t.has(reg, e));
    CHECK(fieldToJson(t.fields[0], t.get(reg, e)) == 2.0);
    CHECK(fieldFromJson(t.fields[0], t.get(reg, e), 3.5));
    CHECK(reg.get<Glow>(e)->strength == doctest::Approx(3.5f));
}

TEST_CASE("reflect: a level entry's components, and floats written short") {
    DANGINE_REFLECT_COMPONENT(Glow, DANGINE_FIELD(strength, "Strength", 0.0f, 5.0f));
    Registry reg;
    const EntityId e = reg.create(), bare = reg.create();
    reg.add<Glow>(e, {});
    const nlohmann::json entry = nlohmann::json::parse(R"({"Glow": {"strength": 1.2, "nope": 1}, "Unknown": {"x": 1}})");
    CHECK(componentsFromJson(reg, e, entry) == 1);
    CHECK(reg.get<Glow>(e)->strength == doctest::Approx(1.2f));
    CHECK(componentsFromJson(reg, bare, entry) == 0); // no Glow on it: nothing added
    CHECK_FALSE(reg.has<Glow>(bare));
    CHECK(fieldToJson(typeOf<Glow>()->fields[0], reg.get<Glow>(e)).dump() == "1.2");
}
