# Mob sprites: the pipeline

How a mob goes from parts to a sprite sheet, and where each stage is checked before the next
(`game/squadfare/tools/mob_sprites/`, the README's "The pipeline" has the table). Checked against the
scripts on 2026-12-30.

```mermaid
flowchart TD
    subgraph Blender["Squadfare: tools/mob_sprites (Blender, headless)"]
        P["1 Parts<br/>intake.py / make_concepts.py<br/>→ Parts.blend"]
        CP{"check_parts.py<br/>names, winding,<br/>palette cells"}
        A["2 Assemble<br/>assemble.py<br/>→ mobs/&lt;Name&gt;.blend on MobRig"]
        N["3 Animate<br/>you (trials: key_reactions.py)<br/>actions in the mob file"]
        R["4 Render frames<br/>render_sheet.py<br/>.part.png, renamed when whole"]
        F{"5 Check frames<br/>frame_ok: not empty,<br/>not solid, not soft"}
        K["6 Pack<br/>&lt;name&gt;.png + &lt;name&gt;.json"]
    end
    subgraph Dev["game/squadfare/dev/mobs/&lt;name&gt;/"]
        FR[("frames/&lt;action&gt;/&lt;direction&gt;_&lt;nn&gt;.png")]
        SH[("&lt;name&gt;.png, &lt;name&gt;.json")]
    end
    subgraph Engine["Engine: the studio"]
        V["7 Review<br/>Assets tab, dev watched folder"]
    end
    G["8 Into the game<br/>assets/sprites/mobs/ (not built yet)"]

    P --> CP
    CP -- fails --> P
    CP -- passes --> A --> N --> R --> FR --> F
    F -- "bad: render again (up to 6)" --> R
    F -- "still bad: FRAME BAD, stop" --> X(["no sheet"])
    F -- "every frame good" --> K --> SH --> V
    FR --> V
    V -- "pose wrong" --> N
    V -- reviewed --> G
```

Stages 1 and 5 are the automatic gates: nothing reaches the rig with a broken piece, and nothing is
packed with a broken frame (the GPU, OpenGL on D3D12, now and then renders an empty, black or smeared
frame without failing). Stage 7 is the eye's gate, for what the checks cannot see: a wrong pose or a
body cut off at the cell's edge.
