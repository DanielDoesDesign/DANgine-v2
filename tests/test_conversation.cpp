// Conversations (game/sandbox/src/conversation.h): the JSON format, conditions on flags, and the
// runner stepping through lines, choices and effects (no window: speech advances with dialogueSystem).
#include "conversation.h"
#include <dangine/dialogue.h>
#include "quests.h"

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
    for (int i = 0; i < 2000 && conversationActive(ctx) && conversationChoices(ctx) == 0; ++i) {
        conversationSystem(ctx, 0.05f);
        dangine::dialogueSystem(ctx.scene, 0.05f);
    }
}

} // namespace

TEST_CASE("conversation: parse nodes, choices, effects and ids") {
    ConversationBook book;
    std::string error;
    REQUIRE_MESSAGE(parseConversations(book, "hermit", kSample, error), error);
    const ConversationDef* def = book.find("hermit/talk");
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
    ConversationBook book;
    std::string error;
    CHECK_FALSE(parseConversations(book, "x", R"({"a": [{"goto": "nowhere"}]})", error));
    CHECK(error.find("nowhere") != std::string::npos);
    CHECK_FALSE(parseConversations(book, "x", R"({"a": [{"do": "dance"}]})", error));
    CHECK(error.find("dance") != std::string::npos);
    CHECK_FALSE(parseConversations(book, "x",
                                   R"({"a": [{"choices": [{"text":"1"},{"text":"2"},{"text":"3"},{"text":"4"},{"text":"5"}]}]})",
                                   error));
    CHECK_FALSE(parseConversations(book, "x", "{ not json", error));
    CHECK(book.conversations.empty());
}

TEST_CASE("conversation: conditions on world and local flags") {
    const std::set<std::string> flags{"a", "b"};
    CHECK(conditionsMet({}, flags));
    CHECK(conditionsMet({"a", "b"}, flags));
    CHECK_FALSE(conditionsMet({"a", "c"}, flags));
    CHECK(conditionsMet({"!c"}, flags));
    CHECK_FALSE(conditionsMet({"!a"}, flags));
    CHECK(conditionsMet({"talk:idle"}, flags, {"talk:idle"}));
    CHECK_FALSE(conditionsMet({"!talk:idle"}, flags, {"talk:idle"}));
}

TEST_CASE("conversation: runner speaks, offers choices, applies effects and ends") {
    ConversationBook book;
    std::string error;
    REQUIRE_MESSAGE(parseConversations(book, "hermit", kSample, error), error);
    GameContext ctx;
    ctx.conversations = &book;
    const dangine::Entity hermit = ctx.scene.registry.create();
    ctx.scene.registry.add<dangine::Npc>(hermit, {"hermit", "Tobin"});

    CHECK_FALSE(startConversation(ctx, hermit, "hermit/missing"));
    REQUIRE(startConversation(ctx, hermit, "hermit/talk"));
    CHECK(conversationActive(ctx));
    CHECK(ctx.scene.flags.contains("met")); // node 0's effect, applied as it was entered
    CHECK(dangine::isSpeaking(ctx.scene, hermit));
    runUntilChoiceOrEnd(ctx);
    REQUIRE(conversationChoices(ctx) == 2); // "Secret." needs knows_secret
    CHECK(pickChoice(ctx, 0));
    CHECK(ctx.scene.flags.contains("wants_help"));
    CHECK(ctx.scene.flags.contains("helped"));
    CHECK_FALSE(ctx.scene.flags.contains("met")); // clear
    runUntilChoiceOrEnd(ctx);
    CHECK_FALSE(conversationActive(ctx));

    SUBCASE("met already: the first node is skipped, the hidden choice shows, wheel + E picks") {
        ctx.scene.flags.insert("met");
        ctx.scene.flags.insert("knows_secret");
        REQUIRE(startConversation(ctx, hermit, "hermit/talk"));
        runUntilChoiceOrEnd(ctx);
        REQUIRE(conversationChoices(ctx) == 3);
        moveChoice(ctx, -1); // wraps to the last
        CHECK(conversationUse(ctx) == "picked 3");
        CHECK_FALSE(conversationActive(ctx));
    }
    SUBCASE("ending early keeps the effects so far") {
        REQUIRE(startConversation(ctx, hermit, "hermit/talk"));
        endConversation(ctx);
        CHECK_FALSE(conversationActive(ctx));
        CHECK_FALSE(dangine::isSpeaking(ctx.scene, hermit));
        CHECK(ctx.scene.flags.contains("met"));
    }
}

TEST_CASE("conversation: talking to an NPC runs its quest step") {
    QuestBook quests;
    Quest q;
    q.id = "crypt";
    q.giver = "elder";
    q.title = "The Old Crypt";
    q.goal = "cleared:crypt";
    q.offer = {"Go east."};
    q.progress = {"Hurry."};
    quests.quests.push_back(q);
    quests.idle.push_back("elder|Quiet today.");
    ConversationBook book;
    std::string error;
    REQUIRE(parseConversations(book, "elder", R"({"talk": [
        {"do": "quest"},
        {"if": "talk:offered", "say": "Will you?", "choices": [{"text": "Yes", "do": "set said_yes"}, {"text": "No"}]},
        {"goto": "end"}
    ]})", error));
    GameContext ctx;
    ctx.conversations = &book;
    const dangine::Entity elder = ctx.scene.registry.create();
    ctx.scene.registry.add<dangine::Npc>(elder, {"elder", "Maren"});

    CHECK(talkTo(ctx, quests, elder) == "offered crypt");
    CHECK(ctx.scene.flags.contains("quest:crypt:accepted"));
    runUntilChoiceOrEnd(ctx);
    REQUIRE(conversationChoices(ctx) == 2);
    CHECK(pickChoice(ctx, 0));
    CHECK(ctx.scene.flags.contains("said_yes"));
    runUntilChoiceOrEnd(ctx);
    CHECK_FALSE(conversationActive(ctx));

    CHECK(talkTo(ctx, quests, elder) == "progress crypt"); // no choices this time
    runUntilChoiceOrEnd(ctx);
    CHECK_FALSE(conversationActive(ctx));
    ctx.scene.flags.insert("cleared:crypt");
    CHECK(talkTo(ctx, quests, elder) == "completed crypt");
    CHECK(ctx.scene.flags.contains("quest:crypt:done"));
    CHECK(talkTo(ctx, quests, elder) == "idle");

    SUBCASE("an NPC without a talk file says its quest lines, else its idle line") {
        quests.idle.push_back("hermit|Leave me.");
        const dangine::Entity hermit = ctx.scene.registry.create();
        ctx.scene.registry.add<dangine::Npc>(hermit, {"hermit", "Tobin"});
        CHECK(talkTo(ctx, quests, hermit) == "idle");
        CHECK(conversationActive(ctx));
        REQUIRE(ctx.scene.registry.get<dangine::Speech>(hermit));
        CHECK(ctx.scene.registry.get<dangine::Speech>(hermit)->line == "Leave me.");
    }
}
