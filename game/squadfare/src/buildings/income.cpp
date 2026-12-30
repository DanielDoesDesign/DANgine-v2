#include "buildings/income.h"

#include "buildings/power.h"
#include "buildings/economy.h"

#include <dangine/combat/damage.h>
#include <dangine/combat/team.h>
#include <dangine/devtools.h>

namespace squadfare {

using namespace dangine;
namespace cb = dangine::combat;

namespace {
int g_paid = 0;
int g_standing = 0;
} // namespace

void registerIncome() {
    watch("sf_income_buildings", [] { return static_cast<double>(g_standing); }, "Squadfare: buildings paying their team income (the resource building)");
    watch("sf_income_paid", [] { return static_cast<double>(g_paid); }, "Squadfare: gems the income buildings have paid so far");
}

void incomeSystem(Scene& scene, float dt) {
    int standing = 0;
    scene.registry.each<Income>([&](EntityId e, Income& in) {
        const cb::Health* h = scene.registry.get<cb::Health>(e);
        const cb::Team* team = scene.registry.get<cb::Team>(e);
        if ((h && h->dead) || in.amount <= 0 || in.every <= 0.0f || !powered(scene, e)) return; // low power: no pay (power.h)
        ++standing;
        if (!team || team->id == 0) return; // no side: it pays no one
        in.timer += dt;
        while (in.timer >= in.every) {
            in.timer -= in.every;
            addGems(team->id, in.amount);
            g_paid += in.amount;
        }
    });
    g_standing = standing;
}

} // namespace squadfare
