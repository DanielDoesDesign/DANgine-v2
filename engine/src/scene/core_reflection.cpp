// The engine's components, reflected for the inspector and the tweaks (reflect.h). Only the fields a
// designer tunes: handles, pointers and run-time state stay out.
#include <dangine/reflect.h>

#include <dangine/agent.h>
#include <dangine/ai/brain.h>
#include <dangine/components.h>
#include <dangine/console.h>

namespace dangine {

void registerCoreReflection() {
    static bool done = false;
    if (done) return;
    done = true;
    console().addCommand("reflect_types", "reflect_types [type]: the reflected types (components marked *), or one type's fields",
                         [](const Console::Args& a, std::string& out) {
                             if (a.size() > 1) {
                                 const TypeInfo* t = findType(a[1]);
                                 if (!t) return void(out += "no reflected type " + a[1] + "\n");
                                 for (const FieldInfo& f : t->fields) out += f.name + "  (" + f.label + ")\n";
                                 return;
                             }
                             for (const TypeInfo* t : reflectedComponents()) out += "* " + t->name + "\n";
                         });
    DANGINE_REFLECT_COMPONENT(Transform,
                              DANGINE_FIELD(position, "Position"),
                              DANGINE_FIELD(yawDeg, "Yaw", -360.0f, 360.0f),
                              DANGINE_FIELD(pitchDeg, "Pitch", -180.0f, 180.0f),
                              DANGINE_FIELD(rollDeg, "Roll", -180.0f, 180.0f),
                              DANGINE_FIELD(scale, "Scale"));
    DANGINE_REFLECT_COMPONENT(SpriteVisual,
                              DANGINE_FIELD(size, "Size"),
                              DANGINE_FIELD(frames, "Frames", 1.0f, 64.0f),
                              DANGINE_FIELD(fps, "Frames per second", 0.0f, 60.0f),
                              DANGINE_FIELD(lift, "Lift", -5.0f, 20.0f),
                              DANGINE_FIELD(bob, "Bob", 0.0f, 2.0f),
                              DANGINE_FIELD(phase),
                              DANGINE_FIELD(minLight, "Minimum light", 0.0f, 1.0f),
                              DANGINE_FIELD(fullbright),
                              DANGINE_FIELD(depthOffset, "Depth offset", -5.0f, 5.0f));
    DANGINE_REFLECT_COMPONENT(BlobShadow,
                              DANGINE_FIELD(radius, "Radius", 0.0f, 10.0f),
                              DANGINE_FIELD(drop, "Drop", 0.0f, 20.0f));
    DANGINE_REFLECT_COMPONENT(Draw3D,
                              DANGINE_COLOUR(colour, "Colour"),
                              DANGINE_FIELD(coverage, "Coverage", 0.0f, 1.0f),
                              DANGINE_FIELD(opacity, "Opacity", 0.0f, 1.0f));
    DANGINE_REFLECT_COMPONENT(ModelVisual,
                              DANGINE_FIELD(lift, "Lift", -5.0f, 20.0f),
                              DANGINE_FIELD(bob, "Bob", 0.0f, 2.0f),
                              DANGINE_FIELD(spin, "Spin", -720.0f, 720.0f),
                              DANGINE_COLOUR(tint, "Tint"));
    DANGINE_REFLECT_COMPONENT(RigVisual, DANGINE_COLOUR(tint, "Tint"));
    DANGINE_REFLECT_COMPONENT(LightSource,
                              DANGINE_COLOUR(color, "Colour"),
                              DANGINE_FIELD(radius, "Radius", 0.5f, 40.0f),
                              DANGINE_FIELD(height, "Height", 0.0f, 20.0f),
                              DANGINE_FIELD(intensity, "Intensity", 0.0f, 8.0f),
                              DANGINE_FIELD(pitchDeg, "Spot pitch", 0.0f, 90.0f),
                              DANGINE_FIELD(coneDeg, "Spot cone", 1.0f, 89.0f),
                              DANGINE_FIELD(softness, "Spot softness", 0.0f, 1.0f),
                              DANGINE_FIELD(nightOnly, "Night only"));
    DANGINE_REFLECT_COMPONENT(Tint, DANGINE_COLOUR(color, "Colour"));
    DANGINE_REFLECT_COMPONENT(Interactable,
                              DANGINE_FIELD(prompt),
                              DANGINE_FIELD(action),
                              DANGINE_FIELD(radius, "Radius", 0.0f, 20.0f),
                              DANGINE_FIELD(aim));
    DANGINE_REFLECT_COMPONENT(Portal, DANGINE_FIELD(level), DANGINE_FIELD(spawn), DANGINE_FIELD(message));
    DANGINE_REFLECT_COMPONENT(Sealed, DANGINE_FIELD(flag), DANGINE_FIELD(message));
    DANGINE_REFLECT_COMPONENT(Squash, DANGINE_FIELD(amount, "Amount", 0.0f, 1.0f));
    DANGINE_REFLECT_COMPONENT(Npc, DANGINE_FIELD(id), DANGINE_FIELD(name));
    DANGINE_REFLECT_COMPONENT(UiPanel, DANGINE_FIELD(name, "Panel"));
    // An agent's components (agent.h): run-time state, shown live in the inspector, never tweaked.
    DANGINE_REFLECT_LIVE(Intent,
                         DANGINE_FIELD(move, "Move"),
                         DANGINE_FIELD(yaw, "Yaw (rad)"),
                         DANGINE_FIELD(run, "Run"),
                         DANGINE_FIELD(jump, "Jump"),
                         DANGINE_FIELD(thrust, "Thrust"),
                         DANGINE_FIELD(lift, "Lift"),
                         DANGINE_FIELD(aim, "Aim at"),
                         DANGINE_FIELD(hasAim, "Aiming"));
    DANGINE_REFLECT_LIVE(Controller, DANGINE_FIELD(kind, "Kind"));
    DANGINE_REFLECT_LIVE(Movement, DANGINE_FIELD(rules, "Rules"));
    DANGINE_REFLECT_LIVE(BodyState,
                         DANGINE_FIELD(velocity, "Velocity"),
                         DANGINE_FIELD(onGround, "On the ground"),
                         DANGINE_FIELD(knockedBack, "Knocked back"));
    DANGINE_REFLECT_LIVE(Brain,
                         DANGINE_FIELD(type, "Type"),
                         DANGINE_FIELD(state, "State"),
                         DANGINE_FIELD(stateTime, "Seconds in state"),
                         DANGINE_FIELD(decision, "Decision"));
    DANGINE_REFLECT_LIVE(Visual, DANGINE_FIELD(id, "Id"));
}

} // namespace dangine
