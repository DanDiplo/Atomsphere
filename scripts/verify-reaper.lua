local r = reaper
local workDir = assert(os.getenv("ATOMSPHERE_REAPER_TEST_DIR"), "Set ATOMSPHERE_REAPER_TEST_DIR")
local reportPath = workDir .. "/results.txt"
local templatePath = workDir .. "/Atomsphere-Bass.rpp"
local statePath = workDir .. "/state-check.rpp"
local layers = {
    { name = "Foundation", channel = 1, low = 48, high = 72, minimum = 4, sustain = 3 },
    { name = "Drone", channel = 2, low = 36, high = 55, minimum = 1, firstBeat = 0, sustain = 3 },
    { name = "Particles", channel = 3, low = 72, high = 96, minimum = 1, firstBeat = 3.625 },
    { name = "Motif", channel = 4, low = 60, high = 84, minimum = 4, firstBeat = 0.5 },
    { name = "Pulse", channel = 5, low = 48, high = 67, minimum = 1, firstBeat = 1.75 },
    { name = "Ethereal", channel = 6, low = 72, high = 96, minimum = 1, firstBeat = 2.0, sustain = 3 },
    { name = "Bass", channel = 7, low = 28, high = 43, minimum = 2, firstBeat = 0 },
}
local scale = { [0] = true, [2] = true, [4] = true, [5] = true, [7] = true, [9] = true, [11] = true }
local source, receivers, generator

local function log(message)
    local file = assert(io.open(reportPath, "a"))
    file:write(message, "\n")
    file:close()
end

local function guarded(action)
    local ok, message = xpcall(action, debug.traceback)
    if not ok then
        log("FAIL " .. message)
        if r.GetPlayState() ~= 0 then r.OnStopButton() end
    end
end

local function defer(action)
    r.defer(function() guarded(action) end)
end

local function parameter(name)
    for index = 0, r.TrackFX_GetNumParams(source, generator) - 1 do
        local _, currentName = r.TrackFX_GetParamName(source, generator, index)
        if currentName == name then return index end
    end
    error("Missing FX parameter " .. name)
end

local function setParameter(name, normalised)
    assert(r.TrackFX_SetParamNormalized(source, generator, parameter(name), normalised), "Could not set " .. name)
end

local function addTrack(index, name)
    r.InsertTrackAtIndex(index, false)
    local track = assert(r.GetTrack(0, index))
    r.GetSetMediaTrackInfo_String(track, "P_NAME", name, true)
    return track
end

local function addFx(track, name)
    local index = r.TrackFX_AddByName(track, name, false, -1)
    assert(index >= 0, "REAPER did not discover " .. name)
    return index
end

local function setup()
    assert(r.CountTracks(0) == 0, "Run this test in a blank project")
    log("REAPER " .. r.GetAppVersion())
    local _, audioMode = r.GetAudioDeviceInfo("MODE")
    log("Audio device: " .. tostring(audioMode))

    source = addTrack(0, "Atomsphere")
    generator = addFx(source, "Atomsphere")
    local _, fxName = r.TrackFX_GetFXName(source, generator)
    assert(fxName:match("VST3") and fxName:match("Atomsphere"), "Unexpected FX " .. fxName)
    log("Discovered and instantiated " .. fxName)
    assert(r.TrackFX_GetParamNormalized(source, generator, parameter("Orbital 2 CC number")) == 0,
        "CC modulation did not default to the mod wheel")
    r.SetMediaTrackInfo_Value(source, "B_MAINSEND", 0)

    receivers = {}
    for index, layer in ipairs(layers) do
        local channel = layer.channel
        local track = addTrack(index, ("%s | MIDI %d"):format(layer.name, channel))
        addFx(track, "ReaSynth (Cockos)")
        r.SetMediaTrackInfo_Value(track, "D_VOL", 0.4)
        local send = r.CreateTrackSend(source, track)
        assert(send >= 0, "Could not create send for MIDI channel " .. channel)
        assert(r.SetTrackSendInfo_Value(source, 0, send, "I_SRCCHAN", -1))
        assert(r.SetTrackSendInfo_Value(source, 0, send, "I_MIDIFLAGS", channel | (1 << 5)))
        assert(r.GetTrackSendInfo_Value(source, 0, send, "I_MIDIFLAGS") == channel | (1 << 5))
        receivers[index] = track
    end
    r.SetCurrentBPM(0, 64, false)
    r.SetTrackSelected(source, true)
    r.TrackList_AdjustWindows(false)
    r.UpdateArrange()
    assert(r.TrackFX_GetParamNormalized(source, generator, parameter("Orbital 7 Enabled")) < 0.5,
        "The optional bass must start disabled")
    assert(r.TrackFX_GetParamNormalized(source, generator, parameter("Orbital 4 Motif style")) == 0
        and r.TrackFX_GetParamNormalized(source, generator, parameter("Orbital 5 Pulse style")) == 0,
        "Motif and Pulse should start with their classic parts")
    r.Main_SaveProjectEx(0, templatePath, 0)

    -- Save a media-free copy for REAPER's offline render test.
    r.GetSetProjectInfo(0, "RENDER_SETTINGS", 0, true)
    r.GetSetProjectInfo(0, "RENDER_BOUNDSFLAG", 0, true)
    r.GetSetProjectInfo(0, "RENDER_STARTPOS", 0, true)
    r.GetSetProjectInfo(0, "RENDER_ENDPOS", 62, true)
    r.GetSetProjectInfo(0, "RENDER_TAILFLAG", 0, true)
    r.GetSetProjectInfo(0, "RENDER_SRATE", 48000, true)
    r.GetSetProjectInfo(0, "RENDER_DITHER", 16, true)
    r.GetSetProjectInfo_String(0, "RENDER_FILE", workDir, true)
    r.GetSetProjectInfo_String(0, "RENDER_PATTERN", "offline", true)
    setParameter("Journey", 1)
    setParameter("Journey minutes", 0)
    setParameter("Orbital 7 Enabled", 1)
    setParameter("Tonal root", 5 / 12) -- E.
    setParameter("Scale", 10 / 13) -- Harmonic minor.
    setParameter("Tension", 81 / 101) -- 80, with a separate preset position at the bottom of the range.
    setParameter("Gravity", 76 / 101) -- 75.
    r.Main_SaveProjectEx(0, workDir .. "/offline.rpp", 0)
    setParameter("Journey", 0)
    setParameter("Journey minutes", 14 / 59)

    local generate = parameter("Generate notes")
    local ccProbe = parameter("Send test CC1")
    local preset = parameter("Preset")
    local energy = parameter("Energy")
    assert(r.TrackFX_GetParamNormalized(source, generator, generate) > 0.5, "Notes should be enabled by default")
    r.TrackFX_SetParamNormalized(source, generator, generate, 0)
    r.TrackFX_SetParamNormalized(source, generator, ccProbe, 1)
    r.TrackFX_SetParamNormalized(source, generator, preset, 1)
    r.TrackFX_SetParamNormalized(source, generator, energy, 0.73)
    setParameter("Orbital 4 Enabled", 0)
    setParameter("Orbital 8 Enabled", 1)
    setParameter("Orbital 8 Generator", 1) -- Motion.
    setParameter("Orbital 8 Motion style", 0.9) -- Constellation.
    setParameter("Orbital 8 Motion rate", 0.75) -- Triplet.
    setParameter("Orbital 8 MIDI channel", 11 / 15)
    setParameter("Orbital 8 Density", 0.63)
    setParameter("Orbital 8 Lock variation", 1)
    setParameter("Orbital 8 CC waveform", 0.75) -- Falling saw.
    setParameter("Orbital 8 Drum groove", 6 / 7) -- Broken Beat.
    setParameter("Orbital 8 Drum style", 2 / 3) -- After Hours.
    setParameter("Orbital 8 Kick MIDI note", 61 / 128) -- Remap to note 60.
    setParameter("Orbital 8 Closed hi-hat MIDI note", 0) -- Disable this voice.
    setParameter("Orbital 4 Motif style", 1) -- Call and response.
    setParameter("Orbital 4 Thematic Motif", 1)
    setParameter("Orbital 3 Reply to Motif", 1)
    setParameter("Orbital 5 Pulse style", 2 / 3) -- Triplet.
    setParameter("Orbital 4 Variation", 0.5) -- Second take.
    setParameter("Orbital 5 Variation", 1) -- Third take.
    r.Main_SaveProjectEx(0, statePath, 0)
    r.Main_openProject("noprompt:" .. statePath)
    source = assert(r.GetTrack(0, 0), "Saved project did not reopen")
    generator = r.TrackFX_AddByName(source, "Atomsphere", false, 0)
    assert(generator >= 0, "Could not find the restored VST3")
    assert(r.TrackFX_GetParamNormalized(source, generator, parameter("Generate notes")) < 0.5,
        "Disabled note generation did not survive reload")
    assert(r.TrackFX_GetParamNormalized(source, generator, parameter("Send test CC1")) > 0.5,
        "Enabled CC probe did not survive reload")
    assert(r.TrackFX_GetParamNormalized(source, generator, parameter("Preset")) > 0.99, "Preset did not survive reload")
    assert(math.abs(r.TrackFX_GetParamNormalized(source, generator, parameter("Tonal root")) - 5 / 12) < 0.001
        and math.abs(r.TrackFX_GetParamNormalized(source, generator, parameter("Scale")) - 10 / 13) < 0.001,
        "Custom root and scale did not survive reload")
    assert(math.abs(r.TrackFX_GetParamNormalized(source, generator, parameter("Energy")) - 0.73) < 0.01,
        "Energy did not survive reload")
    assert(math.abs(r.TrackFX_GetParamNormalized(source, generator, parameter("Tension")) - 81 / 101) < 0.001
        and math.abs(r.TrackFX_GetParamNormalized(source, generator, parameter("Gravity")) - 76 / 101) < 0.001,
        "Tension and Gravity did not survive reload")
    assert(r.TrackFX_GetParamNormalized(source, generator, parameter("Orbital 4 Enabled")) < 0.5,
        "Motif mute did not survive reload")
    assert(r.TrackFX_GetParamNormalized(source, generator, parameter("Orbital 4 Motif style")) == 1
        and r.TrackFX_GetParamNormalized(source, generator, parameter("Orbital 4 Thematic Motif")) == 1
        and math.abs(r.TrackFX_GetParamNormalized(source, generator, parameter("Orbital 5 Pulse style")) - 2 / 3) < 0.001
        and r.TrackFX_GetParamNormalized(source, generator, parameter("Orbital 4 Variation")) == 0.5
        and r.TrackFX_GetParamNormalized(source, generator, parameter("Orbital 5 Variation")) == 1,
        "Motif and Pulse styles or takes did not survive reload")
    log("Motif and Pulse styles and their selected takes survived project reload")
    assert(r.TrackFX_GetParamNormalized(source, generator, parameter("Orbital 3 Reply to Motif")) == 1,
        "Particle replies did not survive reload")
    for name, value in pairs({ ["Orbital 8 Enabled"] = 1, ["Orbital 8 Generator"] = 1,
                               ["Orbital 8 Motion style"] = 0.9, ["Orbital 8 Motion rate"] = 0.75,
                               ["Orbital 8 MIDI channel"] = 11 / 15, ["Orbital 8 Density"] = 0.63,
                               ["Orbital 8 Lock variation"] = 1, ["Orbital 8 CC waveform"] = 0.75,
                               ["Orbital 8 Drum groove"] = 6 / 7, ["Orbital 8 Drum style"] = 2 / 3,
                               ["Orbital 8 Kick MIDI note"] = 61 / 128, ["Orbital 8 Closed hi-hat MIDI note"] = 0 }) do
        assert(math.abs(r.TrackFX_GetParamNormalized(source, generator, parameter(name)) - value) < 0.01,
            name .. " did not survive reload")
    end
    log("Preset, custom root and scale, Energy, Tension, Gravity, mute and an additional Orbital's settings survived reload")
    r.TrackFX_SetParamNormalized(source, generator, parameter("Generate notes"), 1)
    r.TrackFX_SetParamNormalized(source, generator, parameter("Send test CC1"), 0)
    r.TrackFX_SetParamNormalized(source, generator, parameter("Preset"), 0)
    setParameter("Tonal root", 0)
    setParameter("Scale", 0)
    setParameter("Tension", 0)
    setParameter("Gravity", 0)
    setParameter("Orbital 4 Motif style", 0)
    setParameter("Orbital 4 Thematic Motif", 0)
    setParameter("Orbital 3 Reply to Motif", 0)
    setParameter("Orbital 5 Pulse style", 0)
    setParameter("Orbital 4 Variation", 0)
    setParameter("Orbital 5 Variation", 0)
    r.TrackFX_SetParamNormalized(source, generator, parameter("Energy"), 0.55)
    setParameter("Orbital 4 Enabled", 1)
    setParameter("Orbital 8 Enabled", 0)
    setParameter("Orbital 8 Generator", 0)
    setParameter("Orbital 8 Drum groove", 0)
    setParameter("Orbital 8 Drum style", 0)
    setParameter("Orbital 8 Kick MIDI note", 37 / 128)
    setParameter("Orbital 8 Closed hi-hat MIDI note", 43 / 128)
    setParameter("Orbital 8 MIDI channel", 0)
    setParameter("Orbital 8 Density", 1)

    r.SetMediaTrackInfo_Value(source, "I_RECARM", 1)
    r.SetMediaTrackInfo_Value(source, "I_RECINPUT", -1)
    r.SetMediaTrackInfo_Value(source, "I_RECMODE", 4) -- Record MIDI output.
    for index in ipairs(layers) do
        local track = assert(r.GetTrack(0, index))
        r.SetMediaTrackInfo_Value(track, "I_RECARM", 1)
        r.SetMediaTrackInfo_Value(track, "I_RECINPUT", -1)
        r.SetMediaTrackInfo_Value(track, "I_RECMODE", 4)
        receivers[index] = track
    end
end

local function recordedEvents(track)
    local notes, controllers, modulation = {}, {}, {}
    for itemIndex = 0, r.CountTrackMediaItems(track) - 1 do
        local item = r.GetTrackMediaItem(track, itemIndex)
        local take = r.GetActiveTake(item)
        if take and r.TakeIsMIDI(take) then
            local _, noteCount, controllerCount = r.MIDI_CountEvts(take)
            for index = 0, noteCount - 1 do
                local ok, _, _, onset, release, channel, pitch = r.MIDI_GetNote(take, index)
                if ok then
                    notes[#notes + 1] = {
                        channel = channel + 1,
                        pitch = pitch,
                        time = r.MIDI_GetProjTimeFromPPQPos(take, onset),
                        duration = r.MIDI_GetProjTimeFromPPQPos(take, release) - r.MIDI_GetProjTimeFromPPQPos(take, onset),
                    }
                end
            end
            for index = 0, controllerCount - 1 do
                local ok, _, _, _, kind, channel, number, value = r.MIDI_GetCC(take, index)
                if ok and kind == 0xb0 and number == 1 and value == 64 then
                    controllers[channel + 1] = (controllers[channel + 1] or 0) + 1
                elseif ok and kind == 0xb0 then
                    local key = (channel + 1) * 128 + number
                    if not modulation[key] then modulation[key] = {} end
                    table.insert(modulation[key], value)
                end
            end
        end
    end
    return notes, controllers, modulation
end

local function verifyNotes(notes, layer, channel, beatLength)
    table.sort(notes, function(a, b)
        if a.time == b.time then return a.pitch < b.pitch end
        return a.time < b.time
    end)
    assert(#notes >= layer.minimum, ("Expected notes on %s, got %d"):format(layer.name, #notes))
    for _, note in ipairs(notes) do
        assert(note.channel == channel, ("Unexpected channel %d for %s"):format(note.channel, layer.name))
        assert(note.pitch >= layer.low and note.pitch <= layer.high and scale[note.pitch % 12],
            ("Unexpected pitch %d for %s"):format(note.pitch, layer.name))
        assert(note.duration > 0, ("%s ch %d pitch %d at %.4fs has duration %.4fs")
            :format(layer.name, channel, note.pitch, note.time, note.duration))
    end
    if layer.firstBeat then
        assert(math.abs(notes[1].time - layer.firstBeat * beatLength) < 0.04, layer.name .. " is off its first beat")
    end
    if layer.sustain then
        assert(notes[1].duration > layer.sustain, layer.name .. " did not sustain")
    end
end

local function peak(track)
    return math.max(r.Track_GetPeakInfo(track, 0), r.Track_GetPeakInfo(track, 1))
end

local function clearTakes()
    for _, track in ipairs({ source, table.unpack(receivers) }) do
        while r.CountTrackMediaItems(track) > 0 do
            r.DeleteTrackMediaItem(track, r.GetTrackMediaItem(track, 0))
        end
    end
end

local function verifyJourneyEnd()
    clearTakes()
    setParameter("Generate notes", 1)
    setParameter("Journey", 1)
    setParameter("Journey minutes", 0)
    setParameter("Orbital 1 Lock variation", 1)
    r.SetEditCurPos(57, false, false)
    r.Main_OnCommand(1013, 0)
    local started = r.time_precise()
    local heard = false
    local function inspect()
        local notes = recordedEvents(source)
        local foundation = 0
        for _, note in ipairs(notes) do
            assert(note.time < 60 and note.time + note.duration <= 60.04, "Journey recorded a note beyond its end")
            if note.channel == 1 then
                assert(note.time >= 56.95 and note.time < 57.1, "Seek did not restore the held Foundation")
                assert(math.abs(note.time + note.duration - 60) < 0.04, "Foundation did not release at Journey end")
                foundation = foundation + 1
            end
        end
        assert(heard and foundation >= 3, "No sounding Foundation chord after seeking near Journey end")
        log("Journey seek restored the locked Foundation and released at 60 seconds while REAPER kept running")
        log("PASS")
    end
    local function poll()
        assert(r.time_precise() - started < 12, "Journey end test timed out")
        local position = r.GetPlayPosition()
        heard = heard or (position < 59.8 and peak(receivers[1]) > 0.001)
        if position >= 60.8 and (r.GetPlayState() & 4) ~= 0 then
            for _, receiver in ipairs(receivers) do
                assert(peak(receiver) < 0.001, "An instrument was still sounding after the Journey")
            end
            r.OnStopButton()
            defer(inspect)
        else
            defer(poll)
        end
    end
    defer(poll)
end

local function record(bpm, sendCc, nextPass)
    r.SetCurrentBPM(0, bpm, false)
    r.TrackFX_SetParamNormalized(source, generator, parameter("Generate notes"), 1)
    r.TrackFX_SetParamNormalized(source, generator, parameter("Send test CC1"), sendCc and 1 or 0)
    local ccLanes = { [1] = { 11, 0, 8 }, [2] = { 1, 1, 4 }, [3] = { 74, 0.25, 4 } }
    for slot, lane in pairs(ccLanes) do
        local name = "Orbital " .. slot .. " CC "
        setParameter(name .. "modulation", sendCc and 1 or 0)
        setParameter(name .. "number", (lane[1] - 1) / 118)
        setParameter(name .. "waveform", lane[2])
        setParameter(name .. "low", 25 / 127)
        setParameter(name .. "high", 105 / 127)
        setParameter(name .. "period", (lane[3] - 1) / 127)
    end
    r.SetEditCurPos(0, false, false)
    local peaks = { 0, 0, 0, 0, 0, 0, 0 }
    local started = r.time_precise()
    local disabled = false
    r.Main_OnCommand(1013, 0) -- Transport: Record.

    local function inspect()
        local notes, controllers, sourceModulation = recordedEvents(source)
        assert(#notes > 0, "The generator produced no recorded MIDI")
        local sourceNotes = {}
        for _, layer in ipairs(layers) do sourceNotes[layer.channel] = {} end
        for _, note in ipairs(notes) do
            assert(sourceNotes[note.channel], "Unexpected source MIDI channel " .. note.channel)
            table.insert(sourceNotes[note.channel], note)
        end

        local beatLength = 60 / bpm
        for index, track in ipairs(receivers) do
            local layer = layers[index]
            local channel = layer.channel
            local sent = sourceNotes[channel]
            verifyNotes(sent, layer, channel, beatLength)
            local received, receivedCc, receivedModulation = recordedEvents(track)
            verifyNotes(received, layer, 1, beatLength)
            assert(#received == #sent, "A receiver's note count differs from its source channel")
            for i, note in ipairs(received) do
                assert(note.pitch == sent[i].pitch and math.abs(note.time - sent[i].time) < 0.025
                    and math.abs(note.duration - sent[i].duration) < 0.025,
                    "A received note did not match its source pitch or timing")
            end
            assert(peaks[index] > 0.001, "No ReaSynth audio measured for " .. layer.name)
            assert(peak(track) < 0.001, "ReaSynth output did not go silent after stop for " .. layer.name)
            if sendCc then
                local lane = ccLanes[index]
                local cc = lane and lane[1]
                local probes = cc == 1 and 0 or #sent
                assert((controllers[channel] or 0) == probes and (receivedCc[1] or 0) == probes,
                    "CC1 probe routing collided with modulation")
                if cc then
                    local curve = assert(sourceModulation[channel * 128 + cc], "No source modulation")
                    local delivered = assert(receivedModulation[128 + cc], "No received modulation")
                    local minimumEvents = cc == 1 and 4 or 10
                    assert(#curve >= minimumEvents and #curve == #delivered, "Unexpected CC modulation event count")
                    for point, value in ipairs(curve) do
                        assert(value == delivered[point] and value >= 25 and value <= 105, "CC value did not reach the instrument track")
                    end
                    assert(math.min(table.unpack(curve)) == 25 and math.max(table.unpack(curve)) == 105,
                        "The CC lane missed an endpoint")
                    if cc == 1 then
                        for point, value in ipairs(curve) do
                            assert(value == (point % 2 == 1 and 25 or 105), "Square modulation did not alternate between endpoints")
                        end
                    elseif lane[2] == 0.25 then
                        assert(curve[2] == 28 and curve[5] == 65, "Sine modulation did not trace a curved rise")
                    end
                    log(("Orbital %d CC%d | %d matching source and receiver values | range 25–105"):format(index, cc, #curve))
                end
            end
            log(("%d BPM | channel %d -> %s | notes=%d | peak=%.4f | stopped peak=%.5f | CC1 source=%d receiver=%d")
                :format(bpm, channel, layer.name, #received, peaks[index], peak(track),
                    controllers[channel] or 0, receivedCc[1] or 0))
        end

        if nextPass then
            clearTakes()
            nextPass()
        else
            log("PASS")
        end
    end

    local function poll()
        assert(r.time_precise() - started < 12,
            ("REAPER did not reach the recording stop position (state=%d, time=%.3f)")
                :format(r.GetPlayState(), r.GetPlayPosition()))
        for channel, track in ipairs(receivers) do
            peaks[channel] = math.max(peaks[channel], peak(track))
        end
        local position = r.GetPlayPosition()
        if not disabled and position >= 7.10 and (r.GetPlayState() & 4) ~= 0 then
            -- Record the plug-in's releases before REAPER closes the MIDI takes on Stop.
            r.TrackFX_SetParamNormalized(source, generator, parameter("Generate notes"), 0)
            disabled = true
        end
        if disabled and position >= 7.45 and (r.GetPlayState() & 4) ~= 0 then
            r.OnStopButton()
            local stopped = r.time_precise()
            local function waitForStop()
                assert(r.time_precise() - stopped < 5, "REAPER did not stop recording")
                if r.GetPlayState() == 0 and r.time_precise() - stopped >= 0.7 then
                    inspect()
                else
                    defer(waitForStop)
                end
            end
            defer(waitForStop)
        else
            defer(poll)
        end
    end
    defer(poll)
end

local function verifyDrumsAndTail()
    clearTakes()
    local drumTrack = addTrack(#receivers + 1, "Drums | MIDI 8")
    receivers[#receivers + 1] = drumTrack
    addFx(drumTrack, "ReaSynth (Cockos)") -- MIDI routing probe.
    local send = r.CreateTrackSend(source, drumTrack)
    assert(send >= 0 and r.SetTrackSendInfo_Value(source, 0, send, "I_SRCCHAN", -1))
    assert(r.SetTrackSendInfo_Value(source, 0, send, "I_MIDIFLAGS", 8 | (1 << 5)))
    r.SetMediaTrackInfo_Value(drumTrack, "I_RECARM", 1)
    r.SetMediaTrackInfo_Value(drumTrack, "I_RECINPUT", -1)
    r.SetMediaTrackInfo_Value(drumTrack, "I_RECMODE", 4)
    setParameter("Orbital 8 Generator", 7 / 8) -- Drums.
    setParameter("Orbital 8 MIDI channel", 7 / 15)
    setParameter("Orbital 8 Enabled", 1)
    setParameter("Orbital 8 Lock variation", 0)
    setParameter("Orbital 8 Variation", 0.5) -- Half-time.
    setParameter("Orbital 8 Octave", 1) -- A drum hit must keep its kit mapping.
    setParameter("Orbital 8 Density", 1)
    setParameter("Orbital 7 Enabled", 1)
    setParameter("Generate notes", 1)
    setParameter("Journey", 1)
    setParameter("Journey minutes", 0)
    setParameter("Orbital 1 Lock variation", 0)

    local function recordPass(first, last, inspect)
        setParameter("Generate notes", 1)
        r.SetEditCurPos(first, false, false)
        r.Main_OnCommand(1013, 0)
        local started = r.time_precise()
        local released = false
        local function poll()
            assert(r.time_precise() - started < last - first + 5, "Drums or Journey tail recording stalled")
            local position = r.GetPlayPosition()
            if not released and position >= last - 0.15 then
                setParameter("Generate notes", 0)
                released = true
            end
            if position >= last and (r.GetPlayState() & 4) ~= 0 then
                r.OnStopButton()
                defer(inspect)
            else
                defer(poll)
            end
        end
        defer(poll)
    end

    recordPass(27, 34, function()
        local sourceNotes = recordedEvents(source)
        local drumNotes = recordedEvents(drumTrack)
        local bassTimes = {}
        local routedCount = 0
        for _, note in ipairs(sourceNotes) do
            if note.channel == 7 then bassTimes[#bassTimes + 1] = note.time end
            if note.channel == 8 then routedCount = routedCount + 1 end
        end
        assert(routedCount > 0 and routedCount == #drumNotes, "REAPER lost Drums events on the channel 8 send")
        local kicks, paired = 0, 0
        local voices = {}
        local lastHat, hatCount = nil, 0
        -- Expansion moves the half-time backbeat from side stick (37) to light snare (38).
        -- Pickups and fills can still use the side stick.
        local kit = { [36] = true, [37] = true, [38] = true, [42] = true, [44] = true, [45] = true, [46] = true }
        for _, note in ipairs(drumNotes) do
            assert(note.channel == 1 and note.duration > 0, ("Invalid drum note ch %d pitch %d at %.4fs, lasting %.4fs")
                :format(note.channel, note.pitch, note.time, note.duration))
            assert(kit[note.pitch], ("Drums transposed out of the kit map: pitch %d at %.4fs"):format(note.pitch, note.time))
            voices[note.pitch] = true
            if note.pitch == 42 or note.pitch == 44 or note.pitch == 46 then
                if lastHat then
                    assert(math.abs(note.time - lastHat - 0.25) < 0.025, "Half-time lost its eighth-note hat pulse")
                end
                lastHat = note.time
                hatCount = hatCount + 1
            end
            if note.pitch == 36 then
                local aligned = false
                for _, bassTime in ipairs(bassTimes) do
                    aligned = aligned or math.abs(note.time - bassTime) < 0.012
                end
                paired = paired + (aligned and 1 or 0)
                kicks = kicks + 1
            end
        end
        assert(voices[38], "Journey expansion did not switch the half-time backbeat to light snare")
        assert(kicks >= 2 and voices[42] and voices[46], "Journey expansion did not generate a varied beat")
        assert(paired > 0 and paired < kicks and paired < #bassTimes, "Bass and kick lacked both shared and independent attacks")
        log(("Drums channel 8 -> 1 | %d kicks, %d shared attacks, %d Bass attacks"):format(kicks, paired, #bassTimes))
        assert(hatCount >= 24, "Too few hi-hat notes for seven seconds of eighths")
        log(("Half-time | %d regular eighth-note hats with open accents"):format(hatCount))
        clearTakes()
        setParameter("Journey", 0)
        setParameter("Orbital 8 Drum groove", 4 / 7) -- Four on the Floor.
        setParameter("Orbital 8 Kick MIDI note", 61 / 128)
        setParameter("Orbital 8 Closed hi-hat MIDI note", 0)
        recordPass(0, 2.4, function()
            local quarterKicks = {}
            for _, note in ipairs(recordedEvents(drumTrack)) do
                assert(note.pitch ~= 36 and note.pitch ~= 42, "A remapped or disabled drum voice used its old pitch")
                if note.pitch == 60 then quarterKicks[#quarterKicks + 1] = note.time end
            end
            assert(#quarterKicks >= 4, "Four on the Floor missed a beat while Bass was active")
            for beat, time in ipairs(quarterKicks) do
                assert(math.abs(time - (beat - 1) * 0.5) < 0.025, "A four-on-the-floor kick was off the quarter-note grid")
            end
            log("Four on the Floor kept its quarter-note kicks on mapped note 60 and muted the closed hi-hat")
            clearTakes()
            setParameter("Orbital 8 Kick MIDI note", 37 / 128)
            setParameter("Orbital 8 Closed hi-hat MIDI note", 43 / 128)
            setParameter("Journey", 1)
            recordPass(52, 60.6, function()
                local notes = recordedEvents(source)
                local releases = {}
                for _, note in ipairs(notes) do
                    assert(note.time < 55.25 and note.time + note.duration < 59.9,
                        "An unlocked Orbital played past the Journey tail")
                    local ending = note.time + note.duration
                    if note.channel == 1 and ending > 55.35 then releases[#releases + 1] = ending end
                end
                assert(#releases >= 2 and math.max(table.unpack(releases)) - math.min(table.unpack(releases)) >= 0.35,
                    "The Foundation chord did not release its voices gradually")
                log("The Journey tail staggered unlocked Foundation releases and became silent ahead of the end")
                setParameter("Orbital 8 Enabled", 0)
                verifyJourneyEnd()
            end)
        end)
    end)
end

local function verifyCustomTonality()
    clearTakes()
    setParameter("Tonal root", 5 / 12) -- E.
    setParameter("Scale", 10 / 13) -- Harmonic minor.
    setParameter("Generate notes", 1)
    r.SetEditCurPos(0, false, false)
    r.Main_OnCommand(1013, 0)
    local started = r.time_precise()
    local switched, disabled
    local function inspect()
        local notes = recordedEvents(receivers[1])
        local eMinor = { [0] = true, [3] = true, [4] = true, [6] = true, [7] = true, [9] = true, [11] = true }
        local bbMajor = { [0] = true, [2] = true, [3] = true, [5] = true, [7] = true, [9] = true, [10] = true }
        local tonicE, tonicBb = false, false
        for _, note in ipairs(notes) do
            local pitch = note.pitch % 12
            if note.time < switched - 0.04 then
                assert(eMinor[pitch], "Foundation played outside E harmonic minor")
                assert(note.time + note.duration < switched + 0.15, "A Foundation note stayed held after changing key")
                tonicE = tonicE or pitch == 4
            else
                assert(bbMajor[pitch], "Foundation played outside B-flat major after switching live")
                tonicBb = tonicBb or pitch == 10
            end
        end
        assert(tonicE and tonicBb, "Custom tonality did not sound in both keys")
        log("Foundation played E harmonic minor, released, and resumed in B-flat major during the same take")
        setParameter("Tonal root", 0)
        setParameter("Scale", 0)
        verifyDrumsAndTail()
    end
    local function poll()
        assert(r.time_precise() - started < 10, "Custom tonality switch test timed out")
        local position = r.GetPlayPosition()
        if switched == nil and position >= 1.6 then
            switched = position
            setParameter("Tonal root", 11 / 12) -- B-flat.
            setParameter("Scale", 1 / 13) -- Major.
        elseif switched and not disabled and position >= 4.0 then
            setParameter("Generate notes", 0)
            disabled = true
        elseif disabled and position >= 4.3 then
            r.OnStopButton()
            defer(inspect)
            return
        end
        defer(poll)
    end
    defer(poll)
end

local function reassignOrbital()
    setParameter("Orbital 4 Generator", 4 / 8) -- Pulse.
    setParameter("Orbital 4 MIDI channel", 1) -- Channel 16.
    layers[4] = { name = "Orbital 4 as Pulse", channel = 16, low = 48, high = 67, minimum = 1, firstBeat = 1.75 }
    for send = 0, r.GetTrackNumSends(source, 0) - 1 do
        if r.GetTrackSendInfo_Value(source, 0, send, "I_MIDIFLAGS") == (4 | (1 << 5)) then
            assert(r.SetTrackSendInfo_Value(source, 0, send, "I_MIDIFLAGS", 16 | (1 << 5)))
            log("Reassigned Orbital 4 from Motion/ch 4 to Pulse/ch 16")
            record(120, false, verifyCustomTonality)
            return
        end
    end
    error("Could not reconfigure the receive under test")
end

local function verifyMotion()
    setParameter("Orbital 4 Generator", 1)
    setParameter("Orbital 4 Motion rate", 0.75)
    setParameter("Orbital 4 Motion style", 0.9)
    layers[4] = { name = "Orbital 4 as Constellation", channel = 4, low = 48, high = 84, minimum = 2, firstBeat = 0 }
    record(120, false, reassignOrbital)
end

guarded(function()
    setup()

    -- Let REAPER finish activating the project after the command-line startup script.
    defer(function()
        r.SetEditCurPos(0, false, false)
        r.OnPlayButton()
        local started = r.time_precise()
        local peaks = { 0, 0, 0, 0, 0, 0, 0 }
        local function pollPlayback()
            assert(r.time_precise() - started < 8,
                ("Playback did not advance (state=%d, time=%.3f)"):format(r.GetPlayState(), r.GetPlayPosition()))
            for channel, track in ipairs(receivers) do
                peaks[channel] = math.max(peaks[channel], peak(track))
            end
            if r.GetPlayPosition() >= 4.2 and (r.GetPlayState() & 1) ~= 0 then
                for channel, level in ipairs(peaks) do
                    assert(level > 0.001, "No playback audio measured on track " .. channel)
                end
                log(("Normal playback produced audio on all seven instruments (peaks %.4f, %.4f, %.4f, %.4f, %.4f, %.4f, %.4f)")
                    :format(table.unpack(peaks)))
                -- An added Foundation slot shares the first slot's MIDI addresses during playback.
                setParameter("Orbital 8 Enabled", 1)
                local stage = 1
                local function muted()
                    assert(r.time_precise() - started < 10, "Transport stalled during the shared-note test")
                    local position = r.GetPlayPosition()
                    if stage == 1 and position >= 4.55 then
                        setParameter("Orbital 1 Enabled", 0)
                        stage = 2
                    elseif stage == 2 and position >= 5.1 then
                        assert(peak(receivers[1]) > 0.001, "Muting one owner cut off the other slot's sustained notes")
                        setParameter("Orbital 8 Enabled", 0)
                        stage = 3
                    end
                    if stage ~= 3 or position < 5.8 then
                        defer(muted)
                        return
                    end
                    assert(peak(receivers[1]) < 0.001, "Muting the final owner did not release its sustained notes")
                    log("A shared Foundation chord survived muting one Orbital and released when both were muted")
                    r.OnStopButton()
                    setParameter("Orbital 1 Enabled", 1)
                    defer(function() record(120, false, function() record(60, true, verifyMotion) end) end)
                end
                defer(muted)
            else
                defer(pollPlayback)
            end
        end
        defer(pollPlayback)
    end)
end)
