// Conversations (game/sandbox/src/conversation.h): the JSON format, conditions on flags, and the
// runner stepping through lines, choices and effects (no window: speech advances with dialogueSystem).
#include <dangine/conversation.h>
#include <dangine/dialogue.h>
#include <dangine/quests.h>

#include "game_context.h"

#include <doctest/doctest.h>

namespace {

const char* kSample = R"({
  "talk": [
    {"if": "!met", "say": "Who are you?", "do": "set met", "goto": "ask"},
    {"say": "You again."},
    {"id": "ask", "say": "Well?", "choices": [
      {"text": "Help.", "goto": "help", "do": "set wants_help"},
      {"text": "Secret.", "goto": "secret", "if": "knows_secret"},
      {"text": "Bye.", "goto": "end"}
    ]},
    {"id": "help", "say": ["Take this.", "Go."], "do": ["clear met", "set helped"], "goto": "end"},
    {"id": "secret", "speaker": "player", "say": "I know."}
  ]
})";

// Runs the game's speech and conversation systems until the conversation waits for a choice or ends.
void runUntilChoiceOrEnd(GameContext& ctx) {
    for (int i = 0; i < 2000 && dangine::conversationActive(ctx.scene) && dangine::conversationChoices(ctx.scene) == 0; ++i) {
        dangine::conversationSystem(ctx.scene, 0.05f);
        dangine::dialogueSystem(ctx.scene, 0.05f);
    }
}

} // namespace

TEST_CASE("conversation: parse nodes, choices, effects and ids") {
    dangine::ConversationBook book;
    std::string error;
    REQUIRE_MESSAGE(dangine::parseConversations(book, "hermit", kSample, error), error);
    const dangine::ConversationDef* def = book.find("hermit/talk");
    REQUIRE(def);
    REQUIRE(def->nodes.size() == 5);
    CHECK(def->nodes[0].conditions == std::vector<std::string>{"!met"});
    CHECK(def->nodes[0].effects == std::vector<std::string>{"set met"});
    CHECK(def->nodes[0].next == "ask");
    CHECK(def->find("ask") == 2);
    CHECK(def->nodes[2].choices.size() == 3);
    CHECK(def->nodes[2].choices[1].conditions == std::vector<std::string>{"knows_secret"});
    CHECK(def->nodes[3].lines.size() == 2);
    CHECK(def->nodes[4].speaker == "player");
    CHECK(book.find("hermit/nope") == nullptr);
}

TEST_CASE("conversation: bad files are refused with a reason") {
    dangine::ConversationBook book;
    std::string error;
    CHECK_FALSE(dangine::parseConversations(book, "x", R"({"a": [{"goto": "nowhere"}]})", error));
    CHECK(error.find("nowhere") != std::string::npos);
    CHECK_FALSE(dangine::parseConversations(book, "x", R"({"a": [{"do": "dance"}]})", error));
    CHECK(error.find("dance") != std::string::npos);
    CHECK_FALSE(dangine::parseConversations(book, "x",
                                   R"({"a": [{"choices": [{"text":"1"},{"text":"2"},{"text":"3"},{"text":"4"},{"text":"5"}]}]})",
                                   error));
    CHECK_FALSE(dangine::parseConversations(book, "x", "{ not json", error));
    CHECK(book.conversations.empty());
}

TEST_CASE("conversation: conditions on world and local flags") {
    const std::set<std::string> flags{"a", "b"};
    CHECK(dangine::conditionsMet({}, flags));
    CHECK(dangine::conditionsMet({"a", "b"}, flags));
    CHECK_FALSE(dangine::conditionsMet({"a", "c"}, flags));
    CHECK(dangine::conditionsMet({"!c"}, flags));
    CHECK_FALSE(dangine::conditionsMet({"!a"}, flags));
    CHECK(dangine::conditionsMet({"talk:idle"}, flags, {"talk:idle"}));
    CHECK_FALSE(dangine::conditionsMet({"!talk:idle"}, flags, {"talk:idle"}));
}

TEST_CASE("conversation: runner speaks, offers choices, applies effects and ends") {
    dangine::ConversationBook book;
    std::string error;
    REQUIRE_MESSAGE(dangine::parseConversations(book, "hermit", kSample, error), error);
    GameContext ctx;
    ctx.scene.conversations = &book;
    const dangine::Entity hermit = ctx.scene.registry.create();
    ctx.scene.registry.add<dangine::Npc>(hermit, {"hermit", "Tobin"});

    CHECK_FALSE(dangine::startConversation(ctx.scene, hermit, "hermit/missing"));
    REQUIRE(dangine::startConversation(ctx.scene, hermit, "hermit/talk"));
    CHECK(dangine::conversationActive(ctx.scene));
    CHECK(ctx.scene.flags.contains("met")); // node 0's effect, applied as it was entered
    CHECK(dangine::isSpeaking(ctx.scene, hermit));
    runUntilChoiceOrEnd(ctx);
    REQUIRE(dangine::conversationChoices(ctx.scene) == 2); // "Secret." needs knows_secret
    CHECK(dangine::pickChoice(ctx.scene, 0));
    CHECK(ctx.scene.flags.contains("wants_help"));
    CHECK(ctx.scene.flags.contains("helped"));
    CHECK_FALSE(ctx.scene.flags.contains("met")); // clear
    runUntilChoiceOrEnd(ctx);
    CHECK_FALSE(dangine::conversationActive(ctx.scene));

    SUBCASE("met already: the first node is skipped, the hidden choice shows, wheel + E picks") {
        ctx.scene.flags.insert("met");
        ctx.scene.flags.insert("knows_secret");
        REQUIRE(dangine::startConversation(ctx.scene, hermit, "hermit/talk"));
        runUntilChoiceOrEnd(ctx);
        REQUIRE(dangine::conversationChoices(ctx.scene) == 3);
        dangine::moveChoice(ctx.scene, -1); // wraps to the last
        CHECK(dangine::conversationUse(ctx.scene) == "picked 3");
        CHECK_FALSE(dangine::conversationActive(ctx.scene));
    }
    SUBCASE("ending early keeps the effects so far") {
        REQUIRE(dangine::startConversation(ctx.scene, hermit, "hermit/talk"));
        dangine::endConversation(ctx.scene);
        CHECK_FALSE(dangine::conversationActive(ctx.scene));
        CHECK_FALSE(dangine::isSpeaking(ctx.scene, hermit));
        CHECK(ctx.scene.flags.contains("met"));
    }
}

TEST_CASE("conversation: talking to an NPC runs its quest step") {
    dangine::QuestBook quests;
    dangine::Quest q;
    q.id = "crypt";
    q.giver = "elder";
    q.title = "The Old Crypt";
    q.goal = "cleared:crypt";
    q.offer = {"Go east."};
    q.progress = {"Hurry."};
    quests.quests.push_back(q);
    quests.idle.push_back("elder|Quiet today.");
    dangine::ConversationBook book;
    std::string error;
    REQUIRE(dangine::parseConversations(book, "elder", R"({"talk": [
        {"do": "quest"},
        {"if": "talk:offered", "say": "Will you?", "choices": [{"text": "Yes", "do": "set said_yes"}, {"text": "No"}]},
        {"goto": "end"}
    ]})", error));
    GameContext ctx;
    ctx.scene.conversations = &book;
    const dangine::Entity elder = ctx.scene.registry.create();
    ctx.scene.registry.add<dangine::Npc>(elder, {"elder", "Maren"});

    CHECK(dangine::talkTo(ctx.scene, quests, elder) == "offered crypt");
    CHECK(ctx.scene.flags.contains("quest:crypt:accepted"));
    runUntilChoiceOrEnd(ctx);
    REQUIRE(dangine::conversationChoices(ctx.scene) == 2);
    CHECK(dangine::pickChoice(ctx.scene, 0));
    CHECK(ctx.scene.flags.contains("said_yes"));
    runUntilChoiceOrEnd(ctx);
    CHECK_FALSE(dangine::conversationActive(ctx.scene));

    CHECK(dangine::talkTo(ctx.scene, quests, elder) == "progress crypt"); // no choices this time
    runUntilChoiceOrEnd(ctx);
    CHECK_FALSE(dangine::conversationActive(ctx.scene));
    ctx.scene.flags.insert("cleared:crypt");
    CHECK(dangine::talkTo(ctx.scene, quests, elder) == "completed crypt");
    CHECK(ctx.scene.flags.contains("quest:crypt:done"));
    CHECK(dangine::talkTo(ctx.scene, quests, elder) == "idle");

    SUBCASE("an NPC without a talk file says its quest lines, else its idle line") {
        quests.idle.push_back("hermit|Leave me.");
        const dangine::Entity hermit = ctx.scene.registry.create();
        ctx.scene.registry.add<dangine::Npc>(hermit, {"hermit", "Tobin"});
        CHECK(dangine::talkTo(ctx.scene, quests, hermit) == "idle");
        CHECK(dangine::conversationActive(ctx.scene));
        REQUIRE(ctx.scene.registry.get<dangine::Speech>(hermit));
        CHECK(ctx.scene.registry.get<dangine::Speech>(hermit)->line == "Leave me.");
    }
}
