#include "progression.h"

#include "hud.h"

#include <algorithm>
#include <array>
#include <format>

namespace {

// Cumulative XP to reach each level (index = level). Roughly: a few fights per level early,
// a dungeon's worth later.
constexpr std::array<int, kMaxPlayerLevel + 1> kXpTable{0, 0, 100, 260, 480, 760};
constexpr float kHpPerLevel = 20.0f;
constexpr float kDamagePerLevel = 0.12f;

} // namespace

int xpForLevel(int level) { return kXpTable[static_cast<std::size_t>(std::clamp(level, 1, kMaxPlayerLevel))]; }

float levelProgress(const Experience& e) {
    if (e.level >= kMaxPlayerLevel) return 1.0f;
    const int from = xpForLevel(e.level), to = xpForLevel(e.level + 1);
    return std::clamp(static_cast<float>(e.xp - from) / static_cast<float>(to - from), 0.0f, 1.0f);
}

float playerDamageScale(const GameContext& ctx) {
    const Experience* e = ctx.scene.registry.get<Experience>(ctx.scene.playerEntity);
    return 1.0f + kDamagePerLevel * static_cast<float>((e ? e->level : 1) - 1);
}

void giveXp(GameContext& ctx, int amount, std::string_view reason) {
    Experience* e = ctx.scene.registry.get<Experience>(ctx.scene.playerEntity);
    if (!e || amount <= 0) return;
    e->xp += amount;
    ctx.hud->message(std::format("+{} XP ({})", amount, reason));
    while (e->level < kMaxPlayerLevel && e->xp >= xpForLevel(e->level + 1)) {
        ++e->level;
        if (Health* h = ctx.scene.registry.get<Health>(ctx.scene.playerEntity)) {
            h->max += kHpPerLevel;
            h->hp = h->max; // a level-up is a second wind
        }
        ctx.hud->banner(std::format("LEVEL {}", e->level),
                        std::format("Max HP {:.0f}   Damage +{:.0f}%", ctx.scene.registry.get<Health>(ctx.scene.playerEntity)->max,
                                    (playerDamageScale(ctx) - 1.0f) * 100.0f));
        ctx.hud->message(std::format("You reach level {}!", e->level));
    }
}
