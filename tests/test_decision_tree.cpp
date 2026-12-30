#include <dangine/ai/brain.h>
#include <dangine/ai/brain_trace.h>
#include <dangine/ai/decision_tree.h>

#include <doctest/doctest.h>

using namespace dangine;

namespace {
struct View {
    bool hurt = false;
    float health = 1.0f;
    bool work = false;
};

using T = DecisionTree<View>;

const T& tree() {
    static const T t({
        T::branch("under attack", [](const View& v) { return v.hurt; }, {
            T::leaf("retreat", [](const View& v) { return v.health < 0.3f; }),
            T::leaf("fight"),
        }),
        T::branch("busy", {
            T::leaf("work", [](const View& v) { return v.work; }),
        }),
        T::leaf("wander"),
    });
    return t;
}
} // namespace

TEST_CASE("decision tree: the first passing branch, down to a leaf") {
    CHECK(tree().decide({}).leaf == "wander");
    CHECK(tree().decide({}).path == "wander");
    const Decision fight = tree().decide({.hurt = true});
    CHECK(fight.leaf == "fight");
    CHECK(fight.path == "under attack > fight");
    CHECK(tree().decide({.hurt = true, .health = 0.1f}).path == "under attack > retreat");
    CHECK(tree().decide({.work = true}).path == "busy > work");
}

TEST_CASE("decision tree: a branch whose children all fail gives way to the next") {
    // "busy" has no test but its one leaf fails: the walk goes on to "wander", the path without "busy".
    const Decision d = tree().decide({});
    CHECK(d.path == "wander");
    CHECK_FALSE(d.none());
    CHECK(DecisionTree<View>({T::leaf("never", [](const View&) { return false; })}).decide({}).none());
}

TEST_CASE("decision tree: setDecision keeps the path and says when it changed") {
    Brain b;
    CHECK(setDecision(b, tree().decide({})));
    CHECK(b.decision == "wander");
    CHECK_FALSE(setDecision(b, tree().decide({})));
    CHECK(setDecision(b, tree().decide({.hurt = true})));
    CHECK(b.decision == "under attack > fight");
}

TEST_CASE("decision tree: a named tree registers its shape for the editor") {
    static const T named("test_bot", {
        T::branch("under attack", "hit", [](const View& v) { return v.hurt; }, {
            T::leaf("retreat", "health below 30%", [](const View& v) { return v.health < 0.3f; }),
            T::leaf("fight"),
        }),
        T::leaf("wander"),
    });
    const std::vector<TreeNodeInfo>* nodes = brainTree("test_bot");
    REQUIRE(nodes);
    REQUIRE(nodes->size() == 4);
    CHECK((*nodes)[0].name == "under attack");
    CHECK((*nodes)[0].why == "hit");
    CHECK_FALSE((*nodes)[0].leaf);
    CHECK((*nodes)[1].path == "under attack > retreat");
    CHECK((*nodes)[1].parent == 0);
    CHECK((*nodes)[1].depth == 1);
    CHECK((*nodes)[3].path == "wander");
    CHECK((*nodes)[3].parent == -1);
    CHECK(named.decide({.hurt = true}).path == "under attack > fight");
}

TEST_CASE("decision tree: the tracked agent's walk is recorded") {
    static const T named("test_walk", {
        T::branch("under attack", [](const View& v) { return v.hurt; }, {
            T::leaf("retreat", [](const View& v) { return v.health < 0.3f; }),
        }),
        T::leaf("wander"),
    });
    trackBrain(7);
    Brain b;
    beginThink(8); // not the tracked one: nothing
    CHECK_FALSE(thinkRecording());
    named.decide({.hurt = true});
    endThink(b, 0.1f);
    CHECK(brainRecords().empty());

    beginThink(7);
    CHECK(thinkRecording());
    recordField("health", "100%");
    const Decision d = named.decide({.hurt = true}); // under attack passes, retreat fails: on to wander
    setBrainState(b, d.leaf);
    endThink(b, 0.1f);
    REQUIRE(brainRecords().size() == 1);
    const ThinkRecord& r = brainRecords().back();
    CHECK(r.path == "wander");
    CHECK(r.state == "wander");
    CHECK(r.changed);
    REQUIRE(r.walk.size() == 3);
    CHECK(r.walk[0] == NodeResult::Passed);
    CHECK(r.walk[1] == NodeResult::Failed);
    CHECK(r.walk[2] == NodeResult::Taken);
    REQUIRE(r.fields.size() == 1);
    CHECK(r.fields[0].second == "100%");

    beginThink(7); // the same choice again: recorded, not a change
    named.decide({});
    endThink(b, 0.1f);
    REQUIRE(brainRecords().size() == 2);
    CHECK_FALSE(brainRecords().back().changed);
    trackBrain(kNoEntity);
    CHECK(brainRecords().empty());
}
