// The engine's components, reflected for the inspector and the tweaks (reflect.h). Only the fields a
// designer tunes: handles, pointers and run-time state stay out.
#include <dangine/reflect.h>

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
                              DANGINE_FIELD(coverage, "Coverage", 0.0f, 1.0f));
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
}

} // namespace dangine
