local r = reaper
local folder = assert(os.getenv("ATOMSPHERE_REAPER_TEST_DIR"))
local template = folder .. "/Atomsphere-Conductor.rpp"
local playback = folder .. "/conductor-verification.rpp"
local allMidiInputs = 4096 | (63 << 5)
local source, fx

local function log(line)
    local file = assert(io.open(folder .. "/results.txt", "a"))
    file:write(line, "\n")
    file:close()
end

local function defer(action)
    r.defer(function()
        local ok, message = xpcall(action, debug.traceback)
        if not ok then
            log("FAIL " .. message)
            r.OnStopButton()
        end
    end)
end

local function parameter(name)
    for index = 0, r.TrackFX_GetNumParams(source, fx) - 1 do
        local _, label = r.TrackFX_GetParamName(source, fx, index)
        if label == name then return index end
    end
    error("Missing Atomsphere parameter " .. name)
end

local function set(name, value)
    assert(r.TrackFX_SetParamNormalized(source, fx, parameter(name), value))
end

local function get(name) return r.TrackFX_GetParamNormalized(source, fx, parameter(name)) end

local function addTrack(index, name)
    r.InsertTrackAtIndex(index, false)
    local track = assert(r.GetTrack(0, index))
    r.GetSetMediaTrackInfo_String(track, "P_NAME", name, true)
    return track
end

local function midiSend(from, to, flags)
    local send = r.CreateTrackSend(from, to)
    assert(send >= 0)
    assert(r.SetTrackSendInfo_Value(from, 0, send, "I_SRCCHAN", -1))
    assert(r.SetTrackSendInfo_Value(from, 0, send, "I_MIDIFLAGS", flags))
    return send
end

local function collect()
    local channels = {}
    local foundation = {}
    for index = 0, r.CountTrackMediaItems(source) - 1 do
        local take = assert(r.GetActiveTake(r.GetTrackMediaItem(source, index)))
        local _, count, ccCount = r.MIDI_CountEvts(take)
        assert(ccCount == 0, "A controller message leaked into the generated output")
        for event = 0, count - 1 do
            local ok, _, _, onset, ending, channel = r.MIDI_GetNote(take, event)
            assert(ok and channel < 8, "A control note leaked into the generated output")
            channels[channel + 1] = (channels[channel + 1] or 0) + 1
            if channel == 0 then
                foundation[#foundation + 1] = { r.MIDI_GetProjQNFromPPQPos(take, onset), r.MIDI_GetProjQNFromPPQPos(take, ending) }
            end
        end
    end
    for channel = 1, 8 do assert(channels[channel], "No generated output on channel " .. channel) end
    local released, resumed = false, false
    for _, note in ipairs(foundation) do
        released = released or (note[1] < 2 and math.abs(note[2] - 2) < 0.04)
        resumed = resumed or math.abs(note[1] - 2.75) < 0.04
    end
    assert(released and resumed, "Foundation did not release and resume on the incoming note positions")
    log("Conductor notes released and resumed Foundation at the recorded positions; generated channels 1–8 carried no input notes or CCs")
    log("PASS")
end

local function play()
    source = assert(r.GetTrack(0, 1))
    fx = r.TrackFX_AddByName(source, "Atomsphere", false, 0)
    assert(fx >= 0 and get("Conductor enabled") == 1 and get("Conductor input channel") == 1,
        "Conductor settings did not reload with the project")
    assert(r.GetMediaTrackInfo_Value(source, "I_RECINPUT") == allMidiInputs
        and r.GetMediaTrackInfo_Value(source, "I_RECMON") == 1
        and r.GetMediaTrackInfo_Value(source, "I_RECARM") == 0,
        "Conductor track did not reload ready to arm for live MIDI")
    log("The Conductor track reloaded with all MIDI inputs and monitoring on, ready to arm")
    local envelope = assert(r.GetFXEnvelope(source, fx, parameter("Orbital 6 Density"), true))
    assert(r.InsertEnvelopePoint(envelope, 0, 1, 1, 0, false, true))
    assert(r.InsertEnvelopePoint(envelope, r.TimeMap2_QNToTime(0, 2.25), 0.6, 1, 0, false, true))
    r.Envelope_SortPoints(envelope)
    r.SetTrackSelected(source, true)
    r.SetMediaTrackInfo_Value(source, "I_RECARM", 1)
    r.SetMediaTrackInfo_Value(source, "I_RECINPUT", -1)
    r.SetMediaTrackInfo_Value(source, "I_RECMODE", 4)
    r.SetEditCurPos(0, false, false)
    r.Main_OnCommand(1013, 0)
    local started = r.time_precise()
    local channelChecked, ccChecked, hostSent, hostChecked, rampChecked = false, false, false, false, false
    local function poll()
        assert(r.time_precise() - started < 16, "Conductor capture stalled")
        local beat = r.TimeMap2_timeToQN(0, r.GetPlayPosition())
        if not channelChecked and beat >= 0.9 then
            assert(math.abs(get("Energy") - 0.55) < 0.01, "Out-of-channel CCs controlled Energy")
            channelChecked = true
        end
        if not ccChecked and beat >= 1.8 then
            assert(get("Energy") > 0.99, "Recorded channel-16 CC1 did not move Energy through VST3")
            ccChecked = true
            log("Recorded channel-16 CC1 controlled Energy; the same CC on channel 15 was filtered")
        end
        if not hostSent and beat >= 2.5 then
            set("Energy", 0.46)
            hostSent = true
        end
        if not hostChecked and beat >= 3.0 then
            assert(math.abs(get("Energy") - 0.46) < 0.011, "The later host edit was overwritten by the MIDI mapping")
            assert(math.abs(get("Orbital 6 Density") - 0.6) < 0.011, "The REAPER density envelope did not reach the plug-in")
            hostChecked = true
        end
        if not rampChecked and beat >= 8.45 then
            assert(math.abs(get("Energy") - 0.35) < 0.011 and math.abs(get("Space") - 0.65) < 0.011,
                "The queued Breakdown gesture did not finish its macro ramps")
            assert(math.abs(get("Orbital 7 Density") - 0.25) < 0.011, "Breakdown did not ramp the active Bass")
            rampChecked = true
            log("REAPER's FX envelope and a later host edit coexisted with MIDI; the queued Breakdown finished its macro and Bass ramps")
        end
        if beat >= 9.2 then
            assert(channelChecked and ccChecked and hostChecked and rampChecked)
            r.OnStopButton()
            defer(collect)
        else
            defer(poll)
        end
    end
    defer(poll)
end

defer(function()
    assert(r.CountTracks(0) == 0)
    log("REAPER " .. r.GetAppVersion() .. " | Conductor VST3 input")
    r.SetCurrentBPM(0, 80, false)
    local controls = addTrack(0, "Conductor | MIDI controls")
    source = addTrack(1, "Atomsphere | Generate")
    fx = r.TrackFX_AddByName(source, "Atomsphere", false, -1)
    assert(fx >= 0, "REAPER did not find Atomsphere")
    assert(get("Conductor enabled") == 0, "Conductor defaulted to enabled")
    r.SetMediaTrackInfo_Value(source, "B_MAINSEND", 0)
    assert(r.SetMediaTrackInfo_Value(source, "I_RECINPUT", allMidiInputs))
    assert(r.SetMediaTrackInfo_Value(source, "I_RECMON", 1))
    local controlSend = midiSend(controls, source, 16)
    local names = { "Foundation", "Drone", "Particles", "Motif", "Pulse", "Ethereal", "Bass", "Drums | Replace ReaSynth with GM kit" }
    for channel, name in ipairs(names) do
        local track = addTrack(channel + 1, name)
        assert(r.TrackFX_AddByName(track, "ReaSynth (Cockos)", false, -1) >= 0)
        r.SetMediaTrackInfo_Value(track, "D_VOL", 0.25)
        midiSend(source, track, channel | (1 << 5))
    end
    local item = assert(r.CreateNewMIDIItemInProj(controls, 0, 12, true))
    local take = assert(r.GetActiveTake(item))
    r.GetSetMediaItemTakeInfo_String(take, "P_NAME", "Channel 16 | Orbital toggles, Energy and Breakdown", true)
    local function ppq(beat) return r.MIDI_GetPPQPosFromProjQN(take, beat) end
    local function note(beat, number)
        assert(r.MIDI_InsertNote(take, false, false, ppq(beat), ppq(beat + 0.1), 15, number, 110, true))
    end
    local function cc(beat, channel, value)
        assert(r.MIDI_InsertCC(take, false, false, ppq(beat), 0xb0, channel - 1, 1, value))
    end
    note(0.25, 66) -- Enable Bass.
    note(0.50, 67) -- Enable Drums.
    cc(0.25, 15, 0)
    cc(0.50, 15, 127)
    cc(1.05, 16, 0)
    cc(1.35, 16, 127)
    note(2.0, 60) -- Stop Foundation mid-chord.
    note(2.75, 60) -- Resume its held harmony.
    note(3.25, 69) -- Breakdown on the next bar.
    r.MIDI_Sort(take)
    set("Conductor enabled", 1)
    set("Conductor input channel", 0) -- Omni for live controllers.
    r.Main_SaveProjectEx(0, template, 0)
    set("Conductor input channel", 1) -- Use 16 and both recorded channels for the filter test.
    assert(r.SetTrackSendInfo_Value(controls, 0, controlSend, "I_MIDIFLAGS", 0))
    r.Main_SaveProjectEx(0, playback, 0)
    r.GetSetProjectInfo(0, "RENDER_SETTINGS", 0, true)
    r.GetSetProjectInfo(0, "RENDER_BOUNDSFLAG", 0, true)
    r.GetSetProjectInfo(0, "RENDER_STARTPOS", 0, true)
    r.GetSetProjectInfo(0, "RENDER_ENDPOS", 9, true)
    r.GetSetProjectInfo(0, "RENDER_TAILFLAG", 0, true)
    r.GetSetProjectInfo(0, "RENDER_SRATE", 48000, true)
    r.GetSetProjectInfo(0, "RENDER_DITHER", 16, true)
    r.GetSetProjectInfo_String(0, "RENDER_FILE", folder, true)
    r.GetSetProjectInfo_String(0, "RENDER_PATTERN", "offline", true)
    r.Main_SaveProjectEx(0, folder .. "/offline.rpp", 0)
    r.Main_openProject("noprompt:" .. playback)
    defer(play)
end)
