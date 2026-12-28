# Services (`dangine/services.h`)

The service locator. Engine-wide services are reached through one place, `services()`, and their
implementation (the backend) can be swapped behind it at runtime. The engine registers its services
at the very start of `run()`, updates them every frame in real time, and stops them in reverse order
after the game shuts down.

Audio is the first service (`audio.md`). `console()`, `cvars()`, `input()` and `jobs()` are still
plain globals; they can move in one at a time later.

## A service

A service is an interface deriving `Service`. It names itself and its default backend, and gives a
null object:

```cpp
class AudioService : public Service {
public:
    static constexpr const char* kServiceName = "audio";
    static constexpr const char* kDefaultBackend = "simulated";
    static std::unique_ptr<AudioService> makeNull();
    ...
};
```

`Service` has virtual hooks, all optional:

| Hook | When |
|---|---|
| `start()` | the backend comes in; false if it cannot run here (the locator keeps the old one) |
| `stop()` | it goes (a swap, or the engine's exit) |
| `update(dt)` | every frame, in real seconds |
| `takeOver(previous)` | a swap: take over what should survive it (audio: the buses, the music where it was) |
| `describe()` | its state, for the `services` command |

## Using it

```cpp
registerBackend<AudioService>("miniaudio", [] { return std::make_unique<MiniaudioAudio>(); }); // a module, at start
services().use<AudioService>("miniaudio");       // swap: start the new one, hand over, stop the old
services().get<AudioService>().play("disc_shoot"); // or the shorthand audio()
```

`get<I>()` never fails:

- With no backend running, it starts `I::kDefaultBackend`.
- If that is missing or will not start, it starts `I::makeNull()`.

A backend named `null` is always there.

The command `services` lists each service: its backend, the backends it has, and its state.
