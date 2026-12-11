#include "core/Conductor.h"

#include <iostream>
#include <stdexcept>

namespace
{
using namespace atomsphere;

void check(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

struct Actions final : ConductorActions
{
    void valueChanged(ControlTarget, int value, int) noexcept override { lastValue = value; }
    void execute(ControlTarget target, const ControlClock&) noexcept override { execution[executions++] = target.control; }
    std::array<Control, 128> execution{};
    std::size_t executions = 0;
    int lastValue = -1;
};

ControlClock clockAt(double beat) { return { beat, beat / 2.0, beat / 2.0, true, 12.0, 7.0 }; }

ControlInput note(int number, int velocity = 127, int channel = 16) { return { MidiControlType::note, channel, number, velocity }; }
ControlInput cc(int number, int value, int channel = 16) { return { MidiControlType::cc, channel, number, value }; }

void controlValues()
{
    Actions actions;
    Conductor engine(actions);
    auto volume = ControlMapping { MidiControlType::cc, 0, 11, { Control::energy }, ControlBehaviour::absolute, 20, 80 };
    volume.invert = true;
    volume.pickup = true;
    const auto velocity = ControlMapping { MidiControlType::note, 0, 62, { Control::velocity, 4 }, ControlBehaviour::velocity, -24, 24 };
    const auto sameSource = ControlMapping { MidiControlType::note, 0, 62, { Control::space }, ControlBehaviour::velocity, 0, 100 };
    auto duplicate = velocity;
    duplicate.channel = 16;
    duplicate.invert = true;
    check(conflictingControls(velocity, duplicate, 16) && !conflictingControls(velocity, sameSource, 16), "Conflict rules.");
    const std::array mappings { volume, velocity, sameSource, duplicate };
    engine.configure(mappings, 16);
    engine.sync({ Control::energy }, 55, false);
    engine.receive(cc(11, 0, 1), clockAt(0));
    engine.receive(cc(11, 0), clockAt(0));
    check(engine.value({ Control::energy }) == 55, "CC jumped before pickup or ignored the channel filter.");
    engine.receive(cc(11, 127), clockAt(0));
    check(engine.value({ Control::energy }) == 20 && actions.lastValue == 20, "Inverted CC scaling or pickup.");
    engine.sync({ Control::energy }, 20, true);
    engine.receive(cc(11, 0), clockAt(1));
    check(engine.value({ Control::energy }) == 80, "Host mirror re-armed pickup.");
    engine.sync({ Control::energy }, 60, false);
    engine.receive(cc(11, 0), clockAt(1));
    check(engine.value({ Control::energy }) == 60, "Automation did not take authority and re-arm pickup.");
    engine.receive(note(62, 32), clockAt(1));
    check(engine.value({ Control::velocity, 4 }) == -12 && engine.value({ Control::space }) == 25,
          "A velocity mapping or multiple targets on one input were lost.");
}

void holdsAndToggles()
{
    Actions actions;
    Conductor engine(actions);
    const std::array mappings {
        ControlMapping { MidiControlType::note, 0, 60, { Control::enabled, 6 }, ControlBehaviour::toggle, 0, 1 },
        ControlMapping { MidiControlType::note, 0, 61, { Control::solo, 4 }, ControlBehaviour::momentary, 0, 1 },
        ControlMapping { MidiControlType::note, 0, 62, { Control::enabled, 7 }, ControlBehaviour::momentary, 0, 1, ControlTiming::bar }
    };
    engine.configure(mappings, 16);
    engine.receive(note(60), clockAt(0));
    engine.receive(note(60), clockAt(0));
    check(engine.value({ Control::enabled, 6 }) == 1, "Repeated note toggled twice.");
    engine.receive(note(60, 0), clockAt(1));
    engine.receive(note(60), clockAt(2));
    check(engine.value({ Control::enabled, 6 }) == 0, "Zero velocity did not release a note.");
    engine.receive(note(61), clockAt(2));
    check(engine.value({ Control::solo, 4 }) == 1, "Momentary did not engage.");
    engine.advance(clockAt(63));
    check(engine.value({ Control::solo, 4 }) == 0, "A missing note-off left a control held.");
    engine.receive(note(61), clockAt(63));
    engine.receive(note(61, 0), clockAt(64));
    check(engine.value({ Control::solo, 4 }) == 0, "Momentary release did not restore the base value.");
    engine.receive(note(62), clockAt(65));
    engine.receive(note(62, 0), clockAt(66));
    engine.advance(clockAt(68));
    check(engine.value({ Control::enabled, 7 }) == 0 && engine.pending() == 0, "A released queued hold still executed.");
    engine.receive(note(61), clockAt(68));
    engine.receive(note(62), clockAt(68));
    engine.reset();
    check(engine.value({ Control::solo, 4 }) == 0 && engine.pending() == 0, "Transport reset did not clear holds and pending commands.");
}

void timingAndRamps()
{
    Actions actions;
    Conductor engine(actions);
    const std::array mappings {
        ControlMapping { MidiControlType::note, 0, 60, { Control::build }, ControlBehaviour::trigger, 0, 1, ControlTiming::bar },
        ControlMapping { MidiControlType::note, 0, 61, { Control::bloom }, ControlBehaviour::trigger, 0, 1, ControlTiming::beat },
        ControlMapping { MidiControlType::note, 0, 62, { Control::dissolve }, ControlBehaviour::trigger, 0, 1, ControlTiming::chord },
        ControlMapping { MidiControlType::note, 0, 63, { Control::genesis }, ControlBehaviour::trigger, 0, 1, ControlTiming::phase },
        ControlMapping { MidiControlType::note, 0, 64, { Control::panic }, ControlBehaviour::trigger, 0, 1, ControlTiming::phrase },
        ControlMapping { MidiControlType::note, 0, 65, { Control::breakdown }, ControlBehaviour::trigger, 0, 1, ControlTiming::phrase }
    };
    engine.configure(mappings, 16);
    engine.receive(note(60), clockAt(0.25));
    engine.receive(note(61), clockAt(3.25));
    engine.receive(note(62), clockAt(3.25));
    engine.receive(note(63), clockAt(3.25));
    engine.receive(note(65), clockAt(3.25));
    check(engine.pending() == 5 && engine.nextSample(clockAt(3), 0.01, 0.005, 200) == 100, "Quantised command sample.");
    engine.advance(clockAt(3.99));
    check(actions.executions == 0, "A queued command ran early.");
    engine.advance(clockAt(4));
    check(actions.executions == 2 && actions.execution[0] == Control::build && actions.execution[1] == Control::bloom,
          "Simultaneous beat and bar commands lost their arrival order.");
    engine.advance(clockAt(12));
    engine.advance(clockAt(14));
    engine.advance(clockAt(16));
    check(actions.executions == 5 && actions.execution[2] == Control::dissolve && actions.execution[3] == Control::genesis
          && actions.execution[4] == Control::breakdown, "Chord, phase and phrase commands did not execute.");

    engine.sync({ Control::energy }, 20, false);
    engine.startRamp({ Control::energy }, 100, 2, false, {}, clockAt(16));
    for (int tick = 1; tick <= 24; ++tick)
        engine.advance(clockAt(16 + tick / 24.0));
    check(engine.value({ Control::energy }) == 60 && engine.rampCount() == 1, "Wrong musical ramp midpoint.");
    engine.startRamp({ Control::energy }, 80, 1, true, 30, clockAt(17));
    check(engine.value({ Control::energy }) == 60, "Interrupting a ramp jumped to a new value.");
    for (int tick = 1; tick <= 48; ++tick)
        engine.advance(clockAt(17 + tick / 24.0));
    check(engine.value({ Control::energy }) == 30 && actions.lastValue == 30 && engine.rampCount() == 0, "Ramp return.");

    for (std::size_t index = 0; index <= maximumPendingControls; ++index)
    {
        engine.receive(note(60, 0), clockAt(19));
        engine.receive(note(60), clockAt(19));
    }
    check(engine.pending() == maximumPendingControls && engine.overflowed(), "Queue overflow was not bounded.");
    engine.receive(note(64), clockAt(19));
    check(engine.pending() == 0 && actions.execution[5] == Control::panic, "Panic did not execute immediately and clear the queue.");
}
}

int main()
{
    try
    {
        controlValues();
        holdsAndToggles();
        timingAndRamps();
        std::cout << "Conductor mapping, scheduling and ramps passed.\n";
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
